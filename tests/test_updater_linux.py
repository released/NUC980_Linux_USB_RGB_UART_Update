#!/usr/bin/env python3
"""Exercise the actual daemon/storage on an owned Linux PTY and temporary files."""
import fcntl, hashlib, os, pty, select, struct, subprocess, tempfile, termios, time, unittest, zlib
from pathlib import Path
PROJECT=Path(__file__).resolve().parents[1]

def frame(op,seq,payload=b'',offset=0):
    h=b'NUA1'+bytes((op,0))+struct.pack('<HII',len(payload),seq,offset)
    return h+struct.pack('<I',zlib.crc32(payload,zlib.crc32(h)))+payload

class Updater(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.workspace=tempfile.TemporaryDirectory(prefix='nu-updater-test-')
        cls.addClassCleanup(cls.workspace.cleanup)
        cls.root=Path(cls.workspace.name);cls.exe=cls.root/'daemon'
        common=cls.root/'test_common'
        subprocess.run(['gcc','-std=c99','-O2','-Wall','-Wextra','-Werror','-I'+str(PROJECT/'shared'),
            str(PROJECT/'tests/test_common.c'),str(PROJECT/'shared/update_protocol.c'),str(PROJECT/'shared/sha256.c'),'-o',str(common)],check=True)
        subprocess.run([str(common)],check=True)
        subprocess.run(['gcc','-std=c99','-O2','-Wall','-Wextra','-Werror','-I'+str(PROJECT/'shared'),
            str(PROJECT/'linux/updater/main.c'),str(PROJECT/'linux/updater/store.c'),
            str(PROJECT/'shared/update_protocol.c'),str(PROJECT/'shared/sha256.c'),'-o',str(cls.exe)],check=True)
    def setUp(self):
        self.case=tempfile.TemporaryDirectory(prefix='case-',dir=self.root)
        self.addCleanup(self.case.cleanup)
        self.store=Path(self.case.name)/'store';self.master,self.slave=pty.openpty();self.sequence=0
        self.addCleanup(os.close,self.master);self.addCleanup(os.close,self.slave)
        self.process=None
        self.addCleanup(self.stop)
        self.start_daemon()
    def check_process(self):
        status=self.process.poll()
        if status is not None:
            self.diagnostics+=self.process.stderr.read().decode(errors='replace')
            raise RuntimeError('Updater exited with code %s:\n%s' % (status,self.diagnostics))
    def wait_ready(self):
        deadline=time.monotonic()+5
        while time.monotonic()<deadline:
            self.check_process()
            if select.select([self.process.stderr],[],[],.1)[0]:
                data=os.read(self.process.stderr.fileno(),4096)
                self.diagnostics+=data.decode(errors='replace')
                if 'nu_uart_updated protocol1:' in self.diagnostics:
                    self.check_process()
                    self.assertTrue((self.store/'active').is_file())
                    return
        raise TimeoutError('Updater startup did not become ready:\n'+self.diagnostics)
    def start_daemon(self):
        self.diagnostics=''
        self.process=subprocess.Popen([str(self.exe),'--device',os.ttyname(self.slave),'--root',str(self.store),'--seed','/bin/true'],stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
        self.wait_ready()
    def stop(self):
        if self.process is None:return
        if self.process.poll() is None:self.process.terminate()
        try:self.process.communicate(timeout=5)
        except subprocess.TimeoutExpired:self.process.kill();self.process.communicate()
    def read(self,n):
        out=b'';deadline=time.monotonic()+3
        while len(out)<n:
            self.check_process()
            if time.monotonic()>deadline:raise TimeoutError('UART mock reply; updater still running:\n'+self.diagnostics)
            if select.select([self.master],[],[],.1)[0]:
                data=os.read(self.master,n-len(out))
                if not data:raise RuntimeError('PTY closed before the complete reply')
                out+=data
        return out
    def request(self,op,payload=b'',offset=0,status=0):
        self.sequence+=1;os.write(self.master,frame(op,self.sequence,payload,offset))
        head=self.read(20);n=struct.unpack_from('<H',head,6)[0];body=self.read(n)
        self.assertEqual(head[:4],b'NUA1');self.assertEqual(head[4],op|128);self.assertEqual(head[5],status)
        self.assertEqual(struct.unpack_from('<I',head,8)[0],self.sequence)
        self.assertEqual(struct.unpack_from('<I',head,16)[0],zlib.crc32(body,zlib.crc32(head[:16])))
        return body
    def active(self):return (self.store/'active').read_text().split()
    def upload(self,data,digest=None,commit_status=0):
        self.request(2,struct.pack('<I',len(data))+(digest or hashlib.sha256(data).digest()))
        for at in range(0,len(data),1024):self.request(3,data[at:at+1024],at)
        self.request(4,offset=len(data),status=commit_status)
    def test_query_cancel_wrong_offset_and_crc(self):
        initial=self.active();data=Path('/bin/false').read_bytes()
        self.assertIn(b'NUAPP1;',self.request(1))
        self.request(2,struct.pack('<I',len(data))+hashlib.sha256(data).digest())
        self.request(3,data[:100],1,status=4)
        bad=bytearray(frame(3,999,data[:100],0));bad[16]^=1;os.write(self.master,bad)
        self.assertFalse(select.select([self.master],[],[],.3)[0])
        self.request(3,data[:100],0);self.request(5)
        self.assertEqual(self.active(),initial)
        self.assertFalse(list(self.store.glob('.incoming-*')))
    def test_sha_elf_install_rollback_and_repeat(self):
        initial=self.active();data=Path('/bin/false').read_bytes()
        self.upload(data,b'\0'*32,3);self.assertEqual(self.active(),initial)
        wrong=bytearray(data);wrong[18]=0;wrong[19]=0
        self.upload(bytes(wrong),commit_status=3);self.assertEqual(self.active(),initial)
        self.upload(data);expected=hashlib.sha256(data).hexdigest()
        self.assertEqual(self.active(),[expected,initial[0]])
        self.assertEqual((self.store/'versions'/expected/'m032_rgb_usb').read_bytes(),data)
        self.upload(data) # Selecting the current version must retain its rollback version.
        self.assertEqual(self.active(),[expected,initial[0]])
        self.assertTrue((self.store/'versions'/initial[0]/'m032_rgb_usb').is_file())
        self.request(1) # Authoritative reconciliation after a caller loses commit evidence.
        self.request(4,offset=len(data),status=4) # A duplicate COMMIT never replays activation.
        self.assertEqual(self.active()[0],expected)
        self.request(6);self.assertEqual(self.active(),[initial[0],expected])
    def test_restart_partial_retains_current(self):
        initial=self.active();data=Path('/bin/false').read_bytes()
        self.request(2,struct.pack('<I',len(data))+hashlib.sha256(data).digest())
        self.request(3,data[:100],0)
        self.process.kill();self.process.communicate()
        # The fixture retains the slave FD across SIGKILL; clear that TTY's flag.
        fcntl.ioctl(self.slave,termios.TIOCNXCL)
        self.start_daemon()
        self.assertEqual(self.active(),initial)
        self.assertFalse(list(self.store.glob('.incoming-*')))
        self.assertFalse((self.store/'.transfer').exists())
        self.assertIn(initial[0].encode(),self.request(1))

if __name__=='__main__':unittest.main(verbosity=2)
