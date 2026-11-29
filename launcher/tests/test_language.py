# SwitchRecomp - Copyright 2026 MZ Labs
"""The launcher's own language: the catalogue, the run-time sentences, and a window that is drawn in it."""

import unittest

from launcher import language, locale


class CatalogueTest(unittest.TestCase):
    def test_every_language_in_the_folder_can_be_loaded(self):
        self.assertIn("zh_cn", locale.LOCALES)
        pairs = locale.strings("zh_cn")
        self.assertGreater(len(pairs), 500)
        for key, value in pairs.items():
            self.assertIsInstance(key, str)
            self.assertIsInstance(value, str)
            self.assertTrue(key.strip(), "an empty key")
            self.assertTrue(value.strip(), "an empty translation of %r" % key)

    def test_the_offered_languages_name_themselves(self):
        offered = language.available()
        self.assertEqual(offered[language.ENGLISH], "English")
        self.assertEqual(offered["zh_cn"], "简体中文")

    def test_english_changes_nothing(self):
        english = language.Language()
        self.assertFalse(english.enabled())
        self.assertEqual(english("GAME FILES"), "GAME FILES")

    def test_an_unknown_language_is_english(self):
        self.assertFalse(language.Language("tlh").enabled())


class TranslateTest(unittest.TestCase):
    def setUp(self):
        self.zh = language.Language("zh_cn")

    def test_an_exact_string(self):
        self.assertEqual(self.zh("SET UP ORBITALS"), "安装轨道双子星")
        self.assertEqual(self.zh("Back up"), "备份")

    def test_a_capitalised_button(self):
        # buttons are drawn in capitals; the catalogue holds the sentence's own capitals
        self.assertEqual(self.zh("SELECT AN EXISTING INSTALLATION FOLDER"), "选择已有的安装文件夹")
        self.assertEqual(self.zh("DISPLAY"), "显示")

    def test_a_sentence_built_at_run_time(self):
        self.assertEqual(self.zh("Version 0.1.6 is ready in 2 min"), "版本 0.1.6 已就绪，用时 2 min")
        self.assertEqual(self.zh("Installation · step 3"), "安装 · 步骤 3")

    def test_a_word_is_not_cut_out_of_a_longer_one(self):
        # INSTALLATION holds INSTALL: a piece-by-piece pass must not leave "安装ATION" behind
        self.assertNotIn("ATION", self.zh("CHOOSE INSTALLATION FOLDER"))

    def test_the_names_of_the_tools_are_kept(self):
        self.assertEqual(self.zh("SwitchRecomp by MZ Labs"), "SwitchRecomp，由 MZ Labs 制作")
        self.assertIn("Vulkan", self.zh("Vulkan device"))

    def test_a_path_or_a_log_line_is_left_alone(self):
        for text in (r"C:\Users\pc\AppData", "event=detect ready=%s", "https://github.com/a/b"):
            self.assertEqual(self.zh(text), text)

    def test_a_description_over_several_lines(self):
        text = ("Borderless fills the monitor at the desktop's resolution.\n\n"
                "Applies the next time you start the game.")
        translated = self.zh(text)
        self.assertIn("无边框", translated)
        self.assertIn("下次启动游戏时生效", translated)

    def test_a_sentence_whose_figure_changes(self):
        self.assertEqual(self.zh("310 GiB free. Allow space for the build and, with NUP, the extracted game."),
                         "310 GiB 可用空间。请为编译产物留空间；用 NUP 时还要为解包出的游戏留空间。")
        self.assertEqual(self.zh("18 GiB free. Allow space for the build and, with NUP, the extracted game."),
                         "18 GiB 可用空间。请为编译产物留空间；用 NUP 时还要为解包出的游戏留空间。")

    def test_an_untranslated_string_stays_as_it_is(self):
        self.assertEqual(self.zh("Nothing here knows this sentence."),
                         "Nothing here knows this sentence.")


class WindowTest(unittest.TestCase):
    """A window drawn in the language: the label, the canvas and the widget that is redrawn after."""

    def setUp(self):
        import tkinter as tk
        try:
            self.root = tk.Tk()
        except tk.TclError as error:      # a machine without a display: the rest of the tests still run
            self.skipTest(str(error))
        self.root.withdraw()
        self.restore = language.current()
        language.use("zh_cn")
        language.apply(self.root)

    def tearDown(self):
        language.use(self.restore.code)
        try:
            self.root.destroy()
        except Exception:
            pass

    def test_a_label_made_by_the_pages_own_helper_is_translated(self):
        from launcher.look import label
        widget = label(self.root, "GAME FILES")
        self.assertEqual(widget.cget("text"), "游戏文件")

    def test_a_label_redrawn_after_is_translated(self):
        import tkinter as tk
        widget = tk.Label(self.root, text="")
        widget.configure(text="SET UP ORBITALS")
        self.assertEqual(widget.cget("text"), "安装轨道双子星")
        widget.config(text="Back up")
        self.assertEqual(widget.cget("text"), "备份")

    def test_a_canvas_text_changed_after_it_is_drawn_is_translated(self):
        import tkinter as tk
        canvas = tk.Canvas(self.root)
        item = canvas.create_text(10, 10, text="BACK")
        canvas.itemconfigure(item, text="TOOLS")
        self.assertEqual(canvas.itemcget(item, "text"), "工具")

    def test_a_page_drawn_before_the_language_is_picked_is_swept(self):
        import tkinter as tk
        widget = tk.Label(self.root, text="SAVES")
        canvas = tk.Canvas(self.root)
        item = canvas.create_text(10, 10, text="BACK")
        language.sweep(self.root)
        self.assertEqual(widget.cget("text"), "存档")
        self.assertEqual(canvas.itemcget(item, "text"), "返回")


if __name__ == "__main__":
    unittest.main()
