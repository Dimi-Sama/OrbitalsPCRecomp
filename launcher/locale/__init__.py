# Liftoff launcher - the launcher's own strings, one module per language.
# Every module exposes STRINGS: English key -> that language.
import importlib

LOCALES = {"zh_cn": "简体中文"}


def strings(code):
    """The pairs of one language, or an empty table when it is unknown."""
    module = importlib.import_module(__name__ + "." + code)
    return module.STRINGS
