import unittest,os,time,threading,ctypes
from pathlib import Path
from unittest.mock import patch
import xan_scene as x

class Check(unittest.TestCase):
    def test_settings(self):
        self.assertFalse(x.configure({'SteamAppId':'1'}))
        self.assertFalse(x.configure({'SteamAppId':'3199170','XAN_SCENE':'0'}))
        env={'SteamAppId':'3199170','DXVK_CONFIG':'dxvk.numCompilerThreads = 6'}
        self.assertTrue(x.configure(env))
        self.assertIn('dxgi.maxFrameLatency = 2',env['DXVK_CONFIG'])
        self.assertEqual(env['DXVK_CONFIG'].count('numCompilerThreads'),1)
    def test_worker_selection(self):
        allowed=set(range(12))
        slow=set(range(4,12))
        self.assertFalse(x.eligible_mask('BloodStrike.exe',allowed,allowed,slow))
        self.assertFalse(x.eligible_mask('BloodStrike.exe',{6},allowed,slow))
        self.assertTrue(x.eligible_mask('BloodStrike.exe',{5,6,7,8},allowed,slow))
        self.assertTrue(x.eligible_mask('dxvk-submit',allowed,allowed,slow))
    def test_parse(self):
        self.assertEqual(x.cpus('0-2,6,9-10\n'),{0,1,2,6,9,10})
    def test_mask(self):
        with patch.object(x,'game',return_value=Path('/proc')/str(os.getpid())),patch.object(x,'sample',return_value={}),patch.object(x.time,'sleep'),patch.object(x.os,'sched_setaffinity') as apply:
            x.schedule({})
            apply.assert_not_called()
    def test_live_worker(self):
        if not Path('/sys/bus/event_source/devices/cpu_atom/cpus').exists():self.skipTest('hybrid only')
        p=x.cpus(Path('/sys/bus/event_source/devices/cpu_core/cpus').read_text()) & os.sched_getaffinity(0)
        e=x.cpus(Path('/sys/bus/event_source/devices/cpu_atom/cpus').read_text()) & os.sched_getaffinity(0)
        if min(len(p),len(e))<2:self.skipTest('needs both core types')
        ready=threading.Event()
        stop=threading.Event()
        def run():
            ctypes.CDLL(None).prctl(15,b'BloodStrike.exe',0,0,0)
            os.sched_setaffinity(0,e)
            ready.set()
            while not stop.is_set():pass
        t=threading.Thread(target=run,daemon=True)
        t.start()
        try:
            self.assertTrue(ready.wait(3))
            with patch.object(x,'game',return_value=Path('/proc')/str(os.getpid())):
                x.schedule({})
                self.assertEqual(os.sched_getaffinity(t.native_id),p)
        finally:stop.set();t.join()
if __name__=='__main__':unittest.main()
