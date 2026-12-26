# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""LAN co-op when another frontend starts the game (RecompLauncher, Quiver): Liftoff's lobby in a small window of its own, then the game.
A controller drives it as it drives Liftoff."""

import tkinter as tk
from pathlib import Path

from . import core, desktop, dialogs, fonts, lan, lobby
from .core import REPO, WINDOWS, LauncherError, game_supported
from .lobby_dialog import LobbyDialog
from .look import BG, INK, px, scale_to, sharp_windows, theme
from .navigation import Navigation
from .pads import Pads, own_copy


class LobbyWindow:
    """`choose()`: the lan.Session both players agreed on, or None. What Navigation asks of an app is here too."""
    process = None

    def __init__(self, game, profiles):
        sharp_windows()
        fonts.load()
        desktop.identity()
        self.profiles = profiles
        self.root = self.stage = root = tk.Tk(className="OrbitalsPCRecomp")
        self.pads = self.navigation = self.timer = None
        self.runtime = game.root / core.EXE
        scale_to(root)
        theme(root)
        self.icon = tk.PhotoImage(file=str(Path(__file__).with_name("assets") / "orbitals-icon.png"))
        root.iconphoto(True, self.icon)
        desktop.dress(root, BG, INK)
        root.title("Liftoff · LAN co-op")
        root.configure(bg=BG)
        width, height = px(760), px(480)
        root.geometry(f"{width}x{height}+{max(0, (root.winfo_screenwidth() - width) // 2)}+{max(0, (root.winfo_screenheight() - height) // 2)}")
        root.protocol("WM_DELETE_WINDOW", self.close)
        own = own_copy(game.root / "SDL3.dll", profiles.root / "tools" / "pads") if WINDOWS else None
        self.pads = Pads(filter(None, (REPO / "bin", own)))
        self.watch_pads()
        self.navigation = Navigation(self)
        self.navigation.tick()

    def choose(self, dialog=LobbyDialog):
        try:
            self.root.lift()
            self.root.focus_force()   # the player just pressed Play in the other frontend
            return dialog(self.root, lambda session: lobby.check_connection(self.runtime, session)).answer
        finally:
            for timer in filter(None, (self.timer, self.navigation.timer)):
                self.root.after_cancel(timer)
            self.pads.close()   # the controllers are the game's now
            self.root.destroy()

    def close(self):
        if dialogs.open_dialogs:
            dialogs.open_dialogs[-1].close()

    def watch_pads(self):
        self.pads.open()
        self.timer = self.root.after(1000, self.watch_pads)

    def focus_main(self):
        if dialogs.open_dialogs:
            dialogs.open_dialogs[-1].refocus()

    def next_tab(self, step):
        """(one page)"""

    def title_screen(self):
        return None


def choose_session(game, profiles):
    if not game_supported(game.ids):
        raise LauncherError("LAN co-op uses the full Orbitals 1.0.5 build.")
    if not lan.supported(game.root / core.EXE):
        raise LauncherError("The installed game has no LAN mode. Update it first.")
    try:
        window = LobbyWindow(game, profiles)
    except tk.TclError as error:
        raise LauncherError(f"The LAN co-op window could not open: {error}") from error
    return window.choose()
