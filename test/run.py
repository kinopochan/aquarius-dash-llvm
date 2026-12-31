#!/usr/bin/env python3
"""run.py prog.elf...: boots each on the hobicom QEMU, writes prog.out, returns 1 if one did not end."""
import subprocess,sys,os,time,select,tempfile,shutil
from concurrent.futures import ThreadPoolExecutor
Q=os.environ.get('HOBICOM_QEMU',os.path.expanduser('~/hobicom-qemu')); LIMIT=float(os.environ.get('RUN_LIMIT','40'))
def run(elf):
    base=os.path.splitext(elf)[0]; d=tempfile.mkdtemp()
    try:
        subprocess.run(['sh-elf-objcopy','-O','binary','-j','.text','-j','.data',elf,d+'/HOBICOM.SYS'],check=True)
        subprocess.run([Q+'/tools/mksd.sh',d+'/sd.img',d+'/HOBICOM.SYS'],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        p=subprocess.Popen([Q+'/qemu/build/qemu-system-sh4eb','-M','hobicom','-bios',Q+'/rom/sdboot.bin','-drive',f'if=sd,format=raw,file={d}/sd.img',
            '-serial','stdio','-monitor','none','-display','none'],stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=open(d+'/err','wb'))
        o=b''; end=time.time()+LIMIT
        while time.time()<end and b'@END' not in o:
            if select.select([p.stdout],[],[],0.2)[0]:
                b=os.read(p.stdout.fileno(),65536)
                if not b: break
                o+=b
        p.kill(); p.wait()
        for l in open(d+'/err',errors='replace'):
            if 'warning: hobicom' in l: print(elf+':',l.strip(),file=sys.stderr)
    finally: shutil.rmtree(d)
    ok=b'@END' in o; i=o.find(b'@BEGIN')
    open(base+'.out','wb').write((o[i:] if i>=0 else o).rstrip()+b'\n')
    return elf,ok
if __name__=='__main__':
    bad=0
    with ThreadPoolExecutor(12) as ex:
        for elf,ok in ex.map(run,sys.argv[1:]):
            if not ok: print('NO END:',elf); bad=1
    sys.exit(bad)
