import unittest,os,time,threading,ctypes
from pathlib import Path
from unittest.mock import patch
import xan_scheduler as x

class Check(unittest.TestCase):
    def test_parse(self):
        self.assertEqual(x.cpus('0-2,6,9-10\n'),{0,1,2,6,9,10})
    def test_mask(self):
        with patch.object(x,'game',return_value=Path('/proc')/str(os.getpid())),patch.object(x,'restricted',return_value={}),patch.object(x.time,'sleep'),patch.object(x.os,'sched_setaffinity') as apply:
            x.tune()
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
                self.assertEqual(x.tune(),(t.native_id,sorted(e),sorted(os.sched_getaffinity(0))))
        finally:stop.set();t.join()
if __name__=='__main__':unittest.main()
