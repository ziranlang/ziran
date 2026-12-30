"""Check replay protocol and corruption guards against real saved campaign data."""
import json
import unittest

import campaign_targets as campaign


class Replay(unittest.TestCase):
    def setUp(self):
        assets = campaign.run.ROOT / 'website/site/assets'
        report = json.loads((assets / 'shovey-phases-linux.json').read_bytes())
        self.times = report['samples']['zx'][0][:4]
        self.text = '\n'.join([
            'SAVE\t/game/ziran-love-benchmark', 'VERSION\t11\t5\t0', 'ENGINE\tLua 5.1',
            'CHECKPOINTS\t176\t' + report['rows_sha256'],
            'PHASES\treplayed phases ' + ' '.join(f'{value:.6f}' for value in self.times),
            'FINISHED\t1'])

    def parse(self, text):
        return campaign.parse(text, lambda p: p == '/game/ziran-love-benchmark')

    def test_complete(self):
        info, row = self.parse(self.text)
        self.assertEqual(info['engine'], ['Lua 5.1'])
        self.assertEqual(list(row.values()), self.times)

    def test_scoped_continue(self):
        loop = ('while more do\n  do\n    if skip then goto next_chunk end\n'
                '    use()\n  end\n  ::next_chunk::\nend')
        self.assertEqual(campaign.lua51(loop, 'json'),
                         'while more do\n  repeat\n    if skip then break end\n    use()\n  until true\nend')
        for changed in (loop.replace('goto', 'return'), loop.replace('  do', '  if x then'),
                        loop + '\ngoto another', loop + loop):
            with self.assertRaises(ValueError):
                campaign.lua51(changed, 'json')

    def test_invalid(self):
        for old, new in [('176\t', '175\t'), (campaign.REFERENCE, '0' * 64),
                         ('11\t5', '11\t4'), ('/game/', '/unexpected/'),
                         ('SAVE', 'IGNORED'), ('PHASES', 'IGNORED'),
                         ('FINISHED\t1', 'FINISHED\t0'), ('FINISHED\t1', ''),
                         ('FINISHED', 'ERROR\tfailed\nFINISHED'), ('ENGINE', 'ENGINE\tother\nENGINE'),
                         (f'{self.times[1]:.6f}', '0.000000'), (f'{self.times[0]:.6f}', 'nan')]:
            with self.subTest(old=old, new=new), self.assertRaises(ValueError):
                self.parse(self.text.replace(old, new))


if __name__ == '__main__':
    unittest.main()
