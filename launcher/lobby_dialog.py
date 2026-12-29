# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""The LAN co-op card: the games open on the network show up by themselves, one press joins, the host accepts, both games start."""

import queue
import tkinter as tk

from .dialogs import Dialog
from .look import BG, CYAN, ENTRY, INK, LINE, PEACH, RED, headline, label, px
from .lobby import Lobby

PLAY_LOCAL = "When the title screens are there, choose Play Local on both machines."


class LobbyDialog(Dialog):
    """`answer`: the lan.Session to start the game with, or None. `make(host)` gives the lobby thread (the tests')."""

    def __init__(self, parent, check, make=None):
        self.answer, self.entry, self.buttons = None, None, []
        self.make = make or (lambda host: Lobby(host, check=check))
        self.lobby, self.old, self.host, self.rooms, self.notice, self.shown, self.timer = None, None, False, [], "", None, None
        self.window = parent.winfo_toplevel()
        self.body = self.card(self.window)
        self.page = tk.Frame(self.body, bg=BG)
        self.page.pack(anchor="w")
        self.begin(False)
        self.poll()
        self.wait(self.window)
        if self.timer:
            self.window.after_cancel(self.timer)

    # the lobby thread

    def begin(self, host):
        """Search (the start) or open a game. The one before has to let go of its port first: poll() starts the next."""
        self.host, self.old = host, self.lobby
        if self.old is not None:
            self.old.stop()
        self.lobby, self.rooms = None, []
        self.show_open("") if host else self.show_rooms()

    def poll(self):
        if not self.cover.winfo_exists():
            return
        if self.lobby is None and (self.old is None or not self.old.is_alive()):
            self.old, self.lobby = None, self.make(self.host)
            self.lobby.start()
        while self.lobby is not None:
            try:
                event = self.lobby.events.get_nowait()
            except queue.Empty:
                break
            getattr(self, "on_" + event[0])(*event[1:])
            if not self.cover.winfo_exists():
                return
        self.timer = self.cover.after(80, self.poll)

    def on_open(self, name):
        self.show_open(name)

    def on_rooms(self, rooms):
        if rooms != self.rooms or self.shown != "rooms":
            self.rooms = rooms
            if self.shown in ("rooms", "connecting"):
                self.show_rooms()

    def on_connecting(self):
        self.show("connecting", "Joining…", "Reaching the other player.", [("Cancel", self.close)])

    def on_code(self, number, who):
        self.notice = ""
        number = number[:3] + " " + number[3:]
        if self.host:
            self.show("code", f"{who} wants to join", "Accept if the other screen shows the same number.",
                      [("Accept", self.lobby.accept), ("Decline", self.lobby.decline)], big=number)
        else:
            self.show("code", f"Joining {who}", "The host sees this number too, and accepts you.", [("Cancel", self.close)], big=number)

    def on_checking(self):
        self.show("checking", "Checking the connection…", "The two games are trying to reach each other.", [("Cancel", self.close)])

    def on_count(self, left):
        self.show("count", "Both players are ready", PLAY_LOCAL, [("Cancel", self.close)], big=str(left))

    def on_ready(self, session):
        self.answer = session
        self.cover.destroy()   # (its thread has ended)

    def on_retry(self, text):
        self.notice = text
        if not self.host:
            self.rooms = []
            self.show_rooms()

    def on_failed(self, text):
        self.show("failed", "LAN co-op could not start", text, [("Close", self.close)])

    # the pages of the card

    def show(self, kind, title, text, buttons, big=None, rooms=()):
        for child in self.page.winfo_children():
            child.destroy()
        self.shown, self.entry, self.buttons = kind, None, []
        headline(self.page, title, size=20, wraplength=px(520)).pack(anchor="w")
        tk.Frame(self.page, bg=BG, width=px(460), height=px(6)).pack()
        if big:
            headline(self.page, big, size=40, color=PEACH).pack(anchor="w", pady=(0, px(4)))
        label(self.page, text, wraplength=px(520)).pack(anchor="w")
        if self.notice:
            label(self.page, self.notice, color=RED, wraplength=px(520)).pack(anchor="w", pady=(px(6), 0))
        if rooms:
            listed = tk.Frame(self.page, bg=BG)
            listed.pack(fill="x", pady=(px(10), 0))
            self.buttons += [self.button(listed, f"{room.name}  ·  {room.route}", lambda room=room: self.join(room), True, side="top") for room in rooms]
        row = tk.Frame(self.page, bg=BG)
        row.pack(anchor="w", pady=(px(12), 0))
        self.buttons += [self.button(row, name, command, not number and not rooms) for number, (name, command) in enumerate(buttons)]
        self.seal(self.page)
        self.refocus()

    def show_rooms(self):
        chosen = self.window.focus_lastfor() if self.shown == "rooms" else None
        kept = str(chosen.cget("text")) if chosen in self.buttons else None
        buttons = [("Create a game", lambda: self.create()), ("Type an address", self.show_address), ("Cancel", self.close)]
        if self.rooms:
            self.show("rooms", "LAN co-op", "Choose the game to join." if len(self.rooms) > 1 else "A game is open. Join it?", buttons, rooms=self.rooms[:5])
        else:
            self.show("rooms", "LAN co-op", "Looking for games on your network… One player creates a game, and it shows up here for the other.", buttons)
        for button in self.buttons:   # what was selected stays selected, except that the first game found takes the place of "Create"
            if str(button.cget("text")) == kept and (not self.rooms or kept != "CREATE A GAME"):
                button.focus_set()

    def show_open(self, name):
        where = f"Your game is open as {name}." if name else "Opening your game…"
        self.show("open", "Waiting for the other player", where + " On the other machine, open LAN CO-OP in Liftoff, or turn LAN co-op on in RecompLauncher and press Play: this game shows up there. "
                  "If a firewall asks, allow Liftoff on private networks.", [("Cancel", self.close)])

    def show_address(self):
        """For networks that carry no announcements, such as Tailscale."""
        self.notice = ""
        self.show("address", "The host's address", "Only needed when the game does not show up by itself, for example over Tailscale.",
                  [("Join", self.join_address), ("Back", self.show_rooms)])
        self.entry = tk.Entry(self.page, bg=ENTRY, fg=INK, insertbackground=INK, relief="flat", highlightthickness=px(2), highlightbackground=LINE,
                              highlightcolor=CYAN, font="TkTextFont")
        self.entry.pack(fill="x", ipady=px(5), pady=(px(8), 0), before=self.page.winfo_children()[-2])
        self.error = label(self.page, "", color=RED, wraplength=px(520))
        self.error.pack(anchor="w", before=self.page.winfo_children()[-3])
        self.seal(self.entry)
        self.entry.bind("<Return>", lambda e: self.join_address())
        self.entry.bind("<Down>", lambda e: self.go(self.entry, 0, 1))
        self.refocus()

    # what the player does

    def create(self):
        self.notice = ""
        self.begin(True)

    def join(self, room):
        self.notice = ""
        if self.lobby is not None:
            self.lobby.join_room(room)

    def join_address(self):
        try:
            if self.lobby is not None:
                self.lobby.join_address(self.entry.get())
        except ValueError as error:
            self.error.configure(text=str(error))
        return "break"

    def close(self):
        for one in (self.lobby, self.old):
            if one is not None:
                one.stop()
        return super().close()
