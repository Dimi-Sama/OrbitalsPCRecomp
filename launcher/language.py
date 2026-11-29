# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""The launcher's own language.

The strings the launcher shows are written in the code, beside the widgets that show them, and
several are built at run time (a version, a size, a count in the middle of a sentence). This
module keeps that arrangement and translates where the text reaches a widget:

- `tr()` maps one string against `locale/<code>.py`, exactly first, then piece by piece for the
  sentences built at run time, always on a whole-word boundary ("INSTALLATION" is never read as
  "INSTALL" + "ATION"), and never inside the names of the tools and the game;
- `apply()` hooks `configure`, `Canvas.create_text` and `Canvas.itemconfigure`, so a page that
  draws itself again cannot put the English back, and sweeps the window once for what was drawn
  before the hook was in place;
- the language is a setting of the profile (`lang`), English is the default, and a language that
  is not in `locale/` falls back to English.

Nothing is sent anywhere, and the files of the kit are never rewritten.
"""

import json
import re
import tkinter as tk
from pathlib import Path

from . import locale as catalogue

ENGLISH = "en"
NAME = "lang"          # the profile key

# Names that must not be cut in two by the piece-by-piece pass.
KEEP = (
    "Orbitals PC Recomp", "SwitchRecomp", "Orbitals", "Liftoff", "RecompLauncher", "Quiver",
    "GitHub", "Vulkan", "Steam Deck", "Steam", "Big Picture", "ExeFS", "RomFS", "NUP",
    "SHA-256", "SPIRV-Tools", "SPIRV", "GCC", "Python", "MZ Labs", "FSR1", "SDL3", "SDL",
    "Xbox", "PlayStation", "Nintendo", "Windows", "Linux",
)

TEXT_WIDGETS = {
    "Label", "Button", "Checkbutton", "Radiobutton", "Menubutton",
    "TLabel", "TButton", "TCheckbutton", "TRadiobutton", "TMenubutton",
    "TLabelframe", "TLabelFrame",
}

# The families a wide language can be drawn in, best first. The launcher's own typefaces hold no
# Chinese, so the Chinese pages use one of these and the headings lose a point of size.
WIDE_FAMILIES = (
    "Microsoft YaHei UI", "Microsoft YaHei", "Noto Sans CJK SC", "Noto Sans SC",
    "Source Han Sans SC", "PingFang SC", "Hiragino Sans GB", "WenQuanYi Micro Hei",
    "SimHei", "DengXian", "SimSun",
)


def has_wide_text(text):
    for character in text:
        if "\u3400" <= character <= "\u9fff" or "\uff00" <= character <= "\uffef":
            return True
    return False


# Sentences whose number changes as the launcher runs: the catalogue cannot hold every one of them.
# Each entry is (pattern, translation with {0}, {1}, … for the groups) — the wording is the
# catalogue's, the figure is what the launcher measured.
PATTERNS = (
    (re.compile(r"^([\d.,]+) GiB free\. Allow space for the build and, with NUP, the extracted game\.$", re.IGNORECASE),
     "{0} GiB 可用空间。请为编译产物留空间；用 NUP 时还要为解包出的游戏留空间。"),
)


class Language:
    """One language, ready to be asked. English changes nothing."""

    def __init__(self, code=ENGLISH):
        self.code = code if code in catalogue.LOCALES else ENGLISH
        self.pairs = dict(catalogue.strings(self.code)) if self.code != ENGLISH else {}
        self.lowered, self.pieces, self.patterns, self.cache = {}, [], {}, {}
        for key, value in self.pairs.items():
            self.lowered.setdefault(key.lower(), value)
        self.pieces = sorted((key for key in self.pairs if len(key) >= 4), key=len, reverse=True)
        # A key that holds a protected name ("(SHA-256)", "Steam Deck") cannot match once the name is a token:
        # those keys are replaced first, before the names are taken out of the way.
        self.special = [key for key in self.pieces if any(name in key for name in KEEP)]
        self.plain = [key for key in self.pieces if key not in set(self.special)]

    def enabled(self):
        return bool(self.pairs)

    def __call__(self, text):
        if not self.enabled() or not isinstance(text, str) or not text:
            return text
        hit = self.cache.get(text)
        if hit is None:
            hit = self.cache[text] = self._translate(text)
        return hit

    def _translate(self, text):
        if "\n" in text:                      # a description written over several lines: translate each line on its own,
            return "\n".join(self(line) for line in text.split("\n"))   # so an error quoted from the OS cannot stall the rest
        exact = self.pairs.get(text)          # a whole description in the catalogue is translated however long it is
        if exact is not None:
            return exact
        if has_wide_text(text) or self._settled(text):
            return text
        exact = self.pairs.get(text)
        if exact is not None:
            return exact
        if text.isupper():                    # buttons are written in capitals, the catalogue is not
            exact = self.lowered.get(text.lower())
            if exact is not None:
                return exact
        built = self._patterns(text)
        if built is not None:
            return built
        built = self._pieces(text)
        return built if has_wide_text(built) else text

    @staticmethod
    def _patterns(text):
        """A sentence whose figure the launcher measures: translated from its shape, not its text."""
        for pattern, wording in PATTERNS:
            match = pattern.match(text)
            if match:
                return wording.format(*match.groups())
        return None

    def _pieces(self, text):
        kept, work = {}, text
        work = self._substitute(self.special, work)
        for index, name in enumerate(KEEP):
            if name in work:
                token = "\x00%d\x00" % index
                kept[token] = name
                work = work.replace(name, token)
        work = self._substitute(self.plain, work)
        for token, name in kept.items():
            work = work.replace(token, name)
        return work

    def _substitute(self, pieces, work):
        for piece in pieces:
            if piece not in work:
                continue
            pattern = self.patterns.get(piece)
            if pattern is None:
                pattern = self.patterns[piece] = re.compile(r"(?<![A-Za-z])" + re.escape(piece) + r"(?![A-Za-z])")
            if pattern.search(work):
                work = pattern.sub(lambda _match, key=piece: self.pairs[key], work)
        return work

    @staticmethod
    def _settled(text):
        """A path, a log line or a very long text: not something the catalogue holds."""
        if len(text) > 400:
            return True
        if ("\\" in text or "/" in text) and " " not in text:
            return True
        return "://" in text or text.startswith("event=")


_current = Language(ENGLISH)
_hooked = False
_wide = None           # the family of the running language, once a window is there
_sweeping = False


def current():
    return _current


def tr(text):
    return _current(text)


def use(code):
    """Pick the language. English is the one that leaves every string as it is."""
    global _current
    _current = Language(code)
    return _current


def available():
    """The languages to offer: English, then what `locale/` holds."""
    return {ENGLISH: "English", **catalogue.LOCALES}


def stored(local):
    """The language the profile asks for, read before the window exists: `lang`, English when unset.

    Read here rather than through `Profiles` because the pages are drawn in this language before the
    launcher has found its profile, and an older or broken `launcher.json` must not stop it opening."""
    try:
        with open(Path(local) / "launcher.json", encoding="utf-8") as handle:
            data = json.load(handle)
    except (OSError, ValueError):
        return ENGLISH
    code = data.get(NAME)
    return code if isinstance(code, str) and code in available() else ENGLISH


def wide_family(root=None):
    """The family that holds the running language, or None while the language is English."""
    global _wide
    if _wide or not _current.enabled():
        return _wide
    root = root or tk._default_root
    if root is None:
        return None
    from tkinter import font as tkfont
    installed = set(tkfont.families(root))
    _wide = next((name for name in WIDE_FAMILIES if name in installed), None)
    return _wide


# --------------------------------------------------------------------------- where the text lands
def apply(root=None):
    """Translate the launcher as it draws, and once what is already drawn. Call after the window exists."""
    global _hooked
    if not _current.enabled():
        return
    if not _hooked:
        _hook(tk.Misc, ("configure", "config"), _options)
        _hook(tk.Canvas, ("itemconfigure", "itemconfig"), _options, takes_item=True)
        _hook_create_text()
        _hook_toplevels()
        _hooked = True
    sweep(root)


def sweep(root=None):
    """One pass over the window: what was drawn before the hook was in place, and the pages built since."""
    global _sweeping
    root = root or tk._default_root
    if root is None or _sweeping:
        return
    _sweeping = True
    try:
        stack, seen = [root], 0
        while stack and seen < 6000:
            widget = stack.pop()
            seen += 1
            try:
                stack.extend(widget.winfo_children())
            except tk.TclError:
                continue
            try:
                kind = widget.winfo_class()
            except tk.TclError:
                continue
            if kind in TEXT_WIDGETS:
                _text(widget)
            elif kind == "Canvas":
                _canvas(widget)
    finally:
        _sweeping = False


def _options(widget, args, kwargs):
    """The same call, with the text translated. Tk takes the options as keywords or as pairs."""
    if kwargs:
        if isinstance(kwargs.get("text"), str):
            kwargs = dict(kwargs, text=_current(kwargs["text"]))
        if "values" in kwargs:
            try:
                kwargs = dict(kwargs, values=[_current(value) if isinstance(value, str) else value
                                              for value in kwargs["values"]])
            except TypeError:
                pass
        return args, kwargs
    if len(args) >= 2 and args[0] == "text" and isinstance(args[1], str):
        return (args[0], _current(args[1])) + tuple(args[2:]), kwargs
    return args, kwargs


def _hook_create_text():
    """A canvas item drawn after the hook was in place: the title screen is drawn again on every resize."""
    original = tk.Canvas.create_text
    if getattr(original, "_language", False):
        return

    def patched(self, *args, **kwargs):
        if isinstance(kwargs.get("text"), str):
            kwargs = dict(kwargs, text=_current(kwargs["text"]))
        return original(self, *args, **kwargs)

    patched._language = True
    tk.Canvas.create_text = patched


def _hook_toplevels():
    """A window of its own (the report form) is built after the page sweep: sweep it once it is idle."""
    original = tk.Toplevel.__init__
    if getattr(original, "_language", False):
        return

    def patched(self, *args, **kwargs):
        original(self, *args, **kwargs)
        try:
            self.after_idle(lambda: sweep(self))
        except tk.TclError:
            pass

    patched._language = True
    tk.Toplevel.__init__ = patched


def _hook(cls, names, translate, takes_item=False):
    for name in names:
        original = getattr(cls, name, None)
        if original is None or getattr(original, "_language", False):
            continue

        def make(function, item):
            def patched(self, *args, **kwargs):
                if item:
                    tag, rest = args[0], args[1:]
                    rest, kwargs = translate(self, rest, kwargs)
                    return function(self, tag, *rest, **kwargs)
                args, kwargs = translate(self, args, kwargs)
                return function(self, *args, **kwargs)
            patched._language = True
            patched.__doc__ = function.__doc__
            return patched

        setattr(cls, name, make(original, takes_item))


def _text(widget):
    try:
        current = widget.cget("text")
    except tk.TclError:
        return
    if not isinstance(current, str) or not current:
        return
    translated = _current(current)
    if translated != current:
        try:
            widget.configure(text=translated)
        except tk.TclError:
            pass


def _canvas(canvas):
    try:
        items = canvas.find_all()
    except tk.TclError:
        return
    for item in items:
        try:
            current = canvas.itemcget(item, "text")
        except tk.TclError:
            continue
        if not current:
            continue
        translated = _current(current)
        if translated != current:
            try:
                canvas.itemconfigure(item, text=translated)
            except tk.TclError:
                pass
