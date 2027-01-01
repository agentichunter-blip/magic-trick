import tempfile
import unittest
from unittest import mock

import app
import core


class BeginAfterTheBackupFolder(unittest.TestCase):
    """Choosing the backup folder must lead to the question and then the run. In beta.45 and beta.46 INSTALL
    raised between the two; the app has no console, so START only ever seemed to ask for the folder again."""
    @classmethod
    def setUpClass(cls):
        try:
            cls.app = app.App()
        except Exception as exc:   # no display (e.g. a headless CI runner)
            raise unittest.SkipTest('needs a display: %s' % exc)

    @classmethod
    def tearDownClass(cls):
        for job in cls.app.root.tk.splitlist(cls.app.root.tk.call('after', 'info')):   # poll and animate
            cls.app.root.after_cancel(job)
        cls.app.root.destroy()

    def begin(self, operation, pick=None):
        """Press START with every dialog answered and the run itself replaced; (the question, run's arguments)."""
        a = self.app
        with tempfile.TemporaryDirectory() as parent, \
                mock.patch.object(a, 'consent', True), mock.patch.object(a, 'ports', ['TEST-PORT'], create=True), \
                mock.patch.object(a, 'core_pick', pick, create=True), \
                mock.patch.object(app, 'ask_directory', return_value=parent), \
                mock.patch.object(core, 'cloud_service', return_value=None), \
                mock.patch.object(app.messagebox, 'askyesno', return_value=True) as ask, \
                mock.patch.object(a, 'run') as run:
            a.begin(operation)
        run.assert_called_once()
        return ask.call_args[0][1], run.call_args[0]

    def test_install_starts(self):
        for pick in (None, ['gg', 'nes', 'ngp', 'pico8']):
            with self.subTest(pick=pick):
                question, (operation, _, folder) = self.begin('install', pick)
                self.assertEqual(operation, 'install')
                self.assertIn('Magic-Trick-backup-', folder.name)
                for key in pick or core.DEFAULT_PICK:
                    self.assertIn(app.CORE_SHORT[key].lower(), question)
                self.assertEqual('keep what\'s installed' in question, pick is None)
                self.assertNotIn('change', question)   # that is the home screen's link
                # both versions, named: the firmware's alone looked like an older installer
                self.assertIn('Installer ' + core.INSTALLER_VERSION, question)
                self.assertIn('firmware ' + core.RELEASE, question)

    def test_uninstall_starts(self):
        self.assertEqual(self.begin('uninstall')[1][0], 'uninstall')


if __name__ == '__main__':
    unittest.main()
