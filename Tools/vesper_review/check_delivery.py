"""Prove the zip contains the executable/launcher and signed data that were actually played."""
import hashlib,json,sys,zipfile
from pathlib import Path
bundle,identity,out=map(Path,sys.argv[1:4]);info=json.loads(identity.read_text());folder=bundle.name.removesuffix('.zip');base=bundle.parent/folder

def sha(f):
 h=hashlib.sha256()
 for b in iter(lambda:f.read(4<<20),b''):h.update(b)
 return h.hexdigest()

verified={}
with zipfile.ZipFile(bundle) as zip:
 for name,entry in info.items():
  file=base/name;st=file.stat();assert (st.st_ino,st.st_size,st.st_mtime_ns)==(entry['inode'],entry['size'],entry['mtime_ns']),name
  with file.open('rb') as f,zip.open(folder+'/'+name) as z:
   verified[name]=sha(f);assert verified[name]==sha(z),name
with bundle.open('rb') as f:zip_sha=sha(f)
assert zip_sha==Path(str(bundle)+'.sha256').read_text().split()[0];out.write_text(json.dumps({'archive_bytes':bundle.stat().st_size,'zip_sha256':zip_sha,'verified_runtime_payloads':verified},indent=2)+'\n')
