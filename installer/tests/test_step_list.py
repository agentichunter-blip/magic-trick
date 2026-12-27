import threading, unittest

import app

class StepList(unittest.TestCase):
    """Issue #16: the running screen's step list blinks its marker by changing its labels, not by making
    new ones twice a second (new windows flickered, and each was another round trip to the X input
    method, which froze the window when IBus stopped answering)."""

    @classmethod
    def setUpClass(cls):
        try:
            cls.app = app.App()
        except Exception as exc:   # no display (e.g. a headless CI runner)
            raise unittest.SkipTest('needs a display: %s' % exc)

    @classmethod
    def tearDownClass(cls):
        cls.app.root.destroy()

    def test_labels_are_kept_while_the_marker_blinks(self):
        a = self.app
        gate = threading.Event()
        a.run('install', lambda: gate.wait(5), None)
        a.current = a.plan[1]; a.done_steps = {a.plan[0]}
        a.draw_steps()
        first = list(a.step_rows.winfo_children())
        self.assertEqual(len(first), len(a.plan))
        texts = set()
        for _ in range(4):
            a.tick += 1; a.draw_steps()
            self.assertEqual(list(a.step_rows.winfo_children()), first)
            texts.add(first[1].cget('text'))
        self.assertEqual(len(texts), 2)                          # the marker blinks
        self.assertTrue(first[0].cget('text').startswith('■'))   # done
        a.done_steps.add(a.plan[1]); a.current = a.plan[2]; a.draw_steps()
        self.assertTrue(first[1].cget('text').startswith('■'))
        gate.set()
