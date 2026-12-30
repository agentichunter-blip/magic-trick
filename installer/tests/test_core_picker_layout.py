import itertools
import unittest

import app
import core

try:
    import tkinter as tk
    tk.Tk().destroy()
    DISPLAY = True
except Exception:   # no display (e.g. a headless CI runner)
    DISPLAY = False


@unittest.skipUnless(DISPLAY, 'needs a display')
class CorePickerLayout(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = app.App()

    @classmethod
    def tearDownClass(cls):
        for job in cls.app.root.tk.splitlist(cls.app.root.tk.call('after', 'info')):   # poll and animate
            cls.app.root.after_cancel(job)
        cls.app.root.destroy()

    def test_the_picker_does_not_widen_the_window(self):
        # The KEEP line had no wrapping and stretched the window to about 1,700 pixels.
        a = self.app
        a.show_home(); a.root.update()
        home = a.screen.winfo_reqwidth()
        a.show_cores(); a.root.update()
        self.assertLessEqual(a.screen.winfo_reqwidth(), max(home, 844))
        for key in ('gg', 'nes', 'atari', 'ngp'):
            a.toggle_core(key)
        a.root.update()
        self.assertLessEqual(a.screen.winfo_reqwidth(), max(home, 844))

    def test_the_summary_never_splits_a_core_name(self):
        a = self.app
        self.addCleanup(setattr, a, 'core_pick', None)
        for pick in [None] + [list(p) for p in itertools.combinations([k for k, _, _, _ in core.PICKABLE], 4)]:
            a.core_pick = pick
            lines = a.cores_summary(600).split('\n')
            for key in pick or core.DEFAULT_PICK:
                self.assertEqual(sum(app.CORE_SHORT[key] in line for line in lines), 1, (pick, lines))
            self.assertIn('CHANGE ▸', lines[-1])
            for line in lines:
                self.assertLessEqual(int(a.root.tk.call('font', 'measure', a.f_pixel, line)), 600, line)


if __name__ == '__main__':
    unittest.main()
