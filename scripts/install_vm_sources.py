"""Install a verified source archive, preserving an unchanged previous workspace."""
import argparse
import hashlib
from pathlib import Path, PurePosixPath
import tarfile
import tempfile


def archive_files(archive):
    files={}
    total=0
    with tarfile.open(archive,'r:gz') as source:
        for member in source:
            path=PurePosixPath(member.name)
            if (not member.isfile() or path.is_absolute() or '..' in path.parts or
                '\\' in member.name or ':' in member.name or path.as_posix()!=member.name or
                member.name in files or member.name=='.source-archive.sha256'):
                raise RuntimeError('Unsafe or duplicate source archive member: '+member.name)
            total+=member.size
            if total>64*1024*1024:raise RuntimeError('Source archive exceeds the import limit.')
            files[member.name]=(source.extractfile(member).read(),member.mode&0o777)
    if not files:raise RuntimeError('Empty source archive.')
    return files


def install(archive,target,previous=None):
    archive=Path(archive).resolve()
    target=Path(target).absolute()
    parent=target.parent.resolve()
    if target!=parent/target.name or target.resolve()!=target:
        raise RuntimeError('Source target must be a direct, non-linked workspace directory.')
    current=archive_files(archive)
    identity=hashlib.sha256(archive.read_bytes()).hexdigest()
    backup=parent/(target.name+'.before-'+identity[:12])
    old_exists=target.exists()
    if old_exists:
        if not target.is_dir():raise RuntimeError('Source target is not a directory.')
        marker=target/'.source-archive.sha256'
        if not marker.is_file() or marker.is_symlink():
            raise RuntimeError('Existing VM workspace has no recognized origin; preserved: '+str(target))
        origin=marker.read_text().strip()
        if origin==identity:
            print('Reusing current VM source; local edits preserved:',target)
            return target
        if previous is None or origin!=hashlib.sha256(Path(previous).read_bytes()).hexdigest():
            raise RuntimeError('Existing source origin differs; workspace preserved: '+str(target))
        for name,(data,_) in archive_files(previous).items():
            path=target/name
            if path.resolve()!=path or not path.is_file() or path.read_bytes()!=data:
                raise RuntimeError('Previous source was edited or removed; no replacement: '+name)
        if backup.exists():raise RuntimeError('Previous-source backup already exists; preserved: '+str(backup))
    parent.mkdir(parents=True,exist_ok=True)
    # Keep a failed staging directory for inspection rather than deleting unknown data.
    staging=Path(tempfile.mkdtemp(prefix='.rgb-source-import-',dir=parent))
    for name,(data,mode) in current.items():
        path=staging/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
        path.chmod(mode)
    (staging/'.source-archive.sha256').write_text(identity+'\n')
    if old_exists:
        target.rename(backup)
        print('Previous VM workspace preserved:',backup)
    try:
        staging.rename(target)
    except OSError:
        if old_exists and not target.exists():backup.rename(target)
        raise
    print('Installed complete VM source:',target)
    return target


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive',type=Path)
    parser.add_argument('target',type=Path)
    parser.add_argument('--previous-archive',type=Path)
    args=parser.parse_args()
    install(args.archive,args.target,args.previous_archive)
