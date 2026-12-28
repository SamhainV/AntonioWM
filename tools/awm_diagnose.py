#!/usr/bin/env python3
"""Opt-in process/X-server diagnosis; input/focus probe requires --input-probe. No restarts or signals."""
import argparse,json,os,subprocess,time
from pathlib import Path

def process(pid):
 p=Path('/proc')/str(pid)
 result={'pid':pid}
 for name in ['stat','wchan','schedstat','stack']:
  try:result[name]=(p/name).read_text()
  except OSError as error:result[name]={'unavailable':str(error)}
 try:result['fd_count']=len(list((p/'fd').iterdir()))
 except OSError:pass
 return result

def diagnose(pid,display,probe,output,interactive=False):
 result={'monotonic':time.monotonic(),'process':process(pid),'display':display}
 for mode in (['server','wm'] if interactive else ['server']):
  start=time.monotonic()
  try:
   run=subprocess.run([str(probe),mode],env=os.environ|{'DISPLAY':display},capture_output=True,text=True,timeout=5)
   result[mode]={'status':run.returncode,'seconds':time.monotonic()-start,'stdout':run.stdout,'stderr':run.stderr[:4096]}
  except subprocess.TimeoutExpired as error:
   result[mode]={'timeout':True,'seconds':time.monotonic()-start,'partial':(error.stdout or b'').decode(errors='replace') if isinstance(error.stdout,bytes) else error.stdout}
 result['interpretation']='Correlate process wait/CPU, server-only probe and WM map/input probe. A timeout is evidence of missing response, not attribution to NVIDIA or the kernel.'
 output=Path(output)
 fd=os.open(output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
 with os.fdopen(fd,'w') as stream:json.dump(result,stream,indent=2);stream.write('\n')
 return result
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);p.add_argument('--display',required=True);p.add_argument('--probe',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--input-probe',action='store_true',help='Create a temporary window, change focus and inject input; use only when explicitly desired');a=p.parse_args();diagnose(a.pid,a.display,a.probe,a.output,a.input_probe)
