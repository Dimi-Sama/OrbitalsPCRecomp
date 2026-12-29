"""The LAN co-op card: what each side sees, with lobbies that are played by the test."""

import queue
import tempfile
import tkinter as tk
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from launcher import dialogs, look
from launcher.lobby import Room
from launcher.lobby_dialog import LobbyDialog

DECK, OTHER = Room(b"a" * 8, "The Deck", "203.0.113.2", "203.0.113.3"), Room(b"b" * 8, "Laptop", "203.0.113.2", "203.0.113.4")


class Played:
    def __init__(self, host):
        self.host, self.events, self.calls, self.alive = host, queue.SimpleQueue(), [], True

    def start(self): self.calls.append("start")
    def is_alive(self): return self.alive
    def accept(self): self.calls.append("accept")
    def decline(self): self.calls.append("decline")
    def join_room(self, room): self.calls.append(room)

    def stop(self):
        self.calls.append("stop")
        self.alive = False

    def join_address(self, text):
        if text != "100.64.0.2":
            raise ValueError("not an address")
        self.calls.append(text)


class LobbyDialogTest(unittest.TestCase):
    def setUp(self):
        try:
            self.root = tk.Tk()
        except tk.TclError as error:
            self.skipTest(f"no display for Tk: {error}")
        self.addCleanup(self.root.destroy)
        self.root.geometry("1160x755")
        look.theme(self.root)
        self.made, self.errors, self.next = [], [], None
        self.root.report_callback_exception = lambda *error: (self.errors.append(error), self.close())

    def close(self):
        if dialogs.open_dialogs:
            dialogs.open_dialogs[-1].close()

    def play(self, *steps):
        """Each step runs in the open card, one after another. Returns the card's answer."""
        def make(host):
            self.made.append(Played(host))
            return self.made[-1]

        def step(rest):
            self.next = None
            if dialogs.open_dialogs and rest:
                rest[0](dialogs.open_dialogs[-1])
                self.next = self.root.after(250, step, rest[1:])
            elif dialogs.open_dialogs:
                self.close()
        self.root.after(250, step, steps)
        answer = LobbyDialog(self.root, None, make).answer
        if self.next:
            self.root.after_cancel(self.next)
        self.assertEqual(self.errors, [])
        self.assertEqual(dialogs.open_dialogs, [])
        return answer

    def tell(self, *event):
        return lambda card: self.made[-1].events.put(event)

    def names(self, card):
        return [str(b.cget("text")) for b in card.buttons]

    def press(self, name):
        return lambda card: next(b for b in card.buttons if name in str(b.cget("text"))).invoke()

    def expect(self, kind, *names):
        def look_at(card):
            self.assertEqual(card.shown, kind)
            for name in names:
                self.assertTrue(any(name in text for text in self.names(card)), (name, self.names(card)))
        return look_at

    def test_joining(self):
        answer = self.play(self.expect("rooms", "CREATE A GAME"), self.tell("rooms", [DECK]), self.expect("rooms", "THE DECK"),
                           self.press("THE DECK"), self.tell("connecting"), self.tell("code", "012345", "The Deck"), self.expect("code", "CANCEL"),
                           self.tell("checking"), self.tell("count", 3), self.expect("count"), self.tell("ready", "session"))
        self.assertEqual(answer, "session")
        self.assertEqual(self.made[0].calls, ["start", DECK])

    def test_hosting(self):
        answer = self.play(self.press("CREATE"), self.tell("open", "My PC"), self.expect("open", "CANCEL"), self.tell("code", "012345", "The Deck"),
                           self.press("DECLINE"), self.tell("retry", "You declined this player."), self.tell("open", "My PC"), self.expect("open"),
                           self.tell("code", "543210", "The Deck"), self.press("ACCEPT"), self.tell("ready", "session"))
        self.assertEqual(answer, "session")
        self.assertEqual([(one.host, one.calls) for one in self.made], [(False, ["start", "stop"]), (True, ["start", "decline", "accept"])])

    def test_the_first_game_found_is_selected_and_the_selection_stays(self):
        def selected(name):
            return lambda card: self.assertIn(name, str(self.root.focus_lastfor().cget("text")))

        self.play(selected("CREATE"), self.tell("rooms", [DECK]), selected("THE DECK"), lambda card: card.buttons[-1].focus_set(),
                  self.tell("rooms", [DECK, OTHER]), selected("CANCEL"), self.expect("rooms", "THE DECK", "LAPTOP"))

    def test_a_typed_address(self):
        def typed(text):
            def write(card):
                card.entry.delete(0, "end")
                card.entry.insert(0, text)
                card.buttons[0].invoke()
            return write

        self.play(self.press("ADDRESS"), self.tell("rooms", [DECK]), self.expect("address", "JOIN", "BACK"), typed("x"),
                  lambda card: self.assertEqual(card.error.cget("text"), "not an address"), typed("100.64.0.2"))
        self.assertEqual(self.made[0].calls, ["start", "100.64.0.2", "stop"])

    def test_closing_stops_the_lobby(self):
        self.assertIsNone(self.play(self.press("CREATE"), self.press("CANCEL")))
        self.assertTrue(all("stop" in one.calls for one in self.made))

    def test_a_failure_is_said(self):
        self.assertIsNone(self.play(self.tell("failed", "No network."), self.expect("failed", "CLOSE"), self.press("CLOSE")))


class LobbyWindowTest(unittest.TestCase):
    """The lobby on its own, for RecompLauncher and Quiver."""

    def open(self, *steps):
        from launcher.lobby_window import LobbyWindow
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        folder = Path(scratch.name)
        with patch("launcher.lobby_window.Pads") as pads, patch("launcher.lobby_window.sharp_windows"), patch("launcher.lobby_window.fonts.load"):
            pads.return_value.available, pads.return_value.held.return_value = False, set()
            try:
                window = LobbyWindow(SimpleNamespace(root=folder), SimpleNamespace(root=folder, data={}))
            except tk.TclError as error:
                self.skipTest(f"no display for Tk: {error}")
        self.made, errors = [], []
        window.root.report_callback_exception = lambda *error: (errors.append(error), window.close())

        def make(host):
            self.made.append(Played(host))
            return self.made[-1]

        for number, step in enumerate(steps):
            window.root.after(300 * (number + 1), step, window)
        answer = window.choose(lambda parent, check: LobbyDialog(parent, check, make))
        self.assertEqual(errors, [])
        window.pads.close.assert_called_once()
        with self.assertRaises(tk.TclError):   # its window is gone before the game starts
            window.root.winfo_exists()
        self.assertEqual(dialogs.open_dialogs, [])
        return answer

    def test_the_session_of_the_lobby_is_the_answer(self):
        session = object()
        self.assertIs(self.open(lambda window: self.made[0].events.put(("ready", session))), session)

    def test_closing_the_window_cancels(self):
        self.assertIsNone(self.open(lambda window: window.close()))
        self.assertIn("stop", self.made[0].calls)

    def test_a_controller_creates_a_game(self):
        def press(window):
            window.navigation.press("south")
        self.assertIsNone(self.open(press, lambda window: None, lambda window: window.close()))
        self.assertEqual([one.host for one in self.made], [False, True])


if __name__ == "__main__":
    unittest.main()
