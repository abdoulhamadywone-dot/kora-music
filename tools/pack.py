#!/usr/bin/env python3
"""Pack Diagnostic Music, run on Windows (CI):
  collect   downloads the published installer of each effect, checks its fingerprint, installs it silently and
            copies exactly what it installed to stage/  (so the pack holds the released files, not rebuilt ones)
  iss       writes installer/effects.iss, the list read by installer/pack.iss
  state X   checks what is on the computer: X = separate (each effect has its own entry), pack, none
"""
import hashlib, json, os, re, shutil, subprocess, sys, time, urllib.request
sys.stdout.reconfigure(encoding='utf-8')
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CFG = json.load(open(ROOT + '/pack.json', encoding='utf-8')); FX = CFG['effects']
OWNER = 'abdoulhamadywone-dot'
VST = {'x64': r'C:\Program Files\Common Files\VST3', 'x86': r'C:\Program Files (x86)\Common Files\VST3'}
UNINST = r'Software\Microsoft\Windows\CurrentVersion\Uninstall'
version = lambda e: re.search(r'[0-9.]+$', e['tag']).group(0)

def key(appid):
    import winreg
    for view in (winreg.KEY_WOW64_64KEY, winreg.KEY_WOW64_32KEY):
        try:
            k = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, UNINST + '\\{' + appid + '}_is1', 0, winreg.KEY_READ | view)
            return {n: winreg.QueryValueEx(k, n)[0] for n in ('InstallLocation', 'DisplayVersion')}
        except OSError: pass
    return None

def arch(path):
    b = open(path, 'rb').read(4096); pe = int.from_bytes(b[60:64], 'little')
    return {0x8664: 'x64', 0x14c: 'x86'}.get(int.from_bytes(b[pe + 4:pe + 6], 'little'), '?')

def collect():
    os.makedirs('download', exist_ok=True); shutil.rmtree('stage', ignore_errors=True)
    head = {'Accept': 'application/vnd.github+json', 'User-Agent': 'pack'}
    if os.environ.get('GH_TOKEN'): head['Authorization'] = 'Bearer ' + os.environ['GH_TOKEN']
    for e in FX:
        rel = json.load(urllib.request.urlopen(urllib.request.Request(f"https://api.github.com/repos/{OWNER}/{e['repo']}/releases/tags/{e['tag']}", headers=head)))
        a = [x for x in rel['assets'] if x['name'].endswith('Setup.exe')][0]
        f = 'download/' + a['name']; urllib.request.urlretrieve(a['browser_download_url'], f)
        sha = hashlib.sha256(open(f, 'rb').read()).hexdigest()
        assert a['digest'] == 'sha256:' + sha, 'fingerprint of ' + a['name']
        subprocess.run([os.path.abspath(f), '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/TYPE=full'], check=True, timeout=300)
        k = key(e['appid']); assert k and k['DisplayVersion'] == version(e), (e['name'], k)
        for m, d in VST.items():
            src = d + '\\' + e['vst3']; assert os.path.isfile(src) and arch(src) == m, src
            os.makedirs('stage/' + m, exist_ok=True); shutil.copy2(src, 'stage/' + m)
        app = 'stage/app/' + e['id']
        shutil.copytree(k['InstallLocation'], app, ignore=shutil.ignore_patterns('unins*', 'Diagnostic Musique*' if e['id'] == 'koravox' else 'unins*'))
        assert os.path.isfile(app + '/' + e['exe']), e['exe']
        if 'data' in e: shutil.copytree(r'C:\ProgramData' + '\\' + e['data'], 'stage/data/' + e['id'])
        print(f"{e['name']} {version(e)}: {sorted(os.listdir(app))}")

def iss():
    o = ['; written by tools/pack.py', '[Components]']
    for e in FX: o.append(f'Name: "fx\\{e["id"]}"; Description: "{e["name"]} {version(e)} : {e["what"]}"; Types: full vst3 custom')
    o.append('[Files]')
    for e in FX:
        i = e['id']; fresh = f"Fresh('{i}')"
        o += [f'Source: "..\\stage\\x64\\{e["vst3"]}"; DestDir: "{{commoncf64}}\\VST3"; Components: fx\\{i}; Check: Is64BitInstallMode and {fresh}; Flags: ignoreversion restartreplace uninsrestartdelete',
              f'Source: "..\\stage\\x86\\{e["vst3"]}"; DestDir: "{{commoncf32}}\\VST3"; Components: fx\\{i}; Check: {fresh}; Flags: ignoreversion restartreplace uninsrestartdelete',
              f'Source: "..\\stage\\app\\{i}\\*"; Excludes: "{e["exe"]}"; DestDir: "{{app}}\\{i}"; Components: fx\\{i}; Check: {fresh}; Flags: ignoreversion recursesubdirs createallsubdirs',
              f'Source: "..\\stage\\app\\{i}\\{e["exe"]}"; DestDir: "{{app}}\\{i}"; Components: fx\\{i} and apps; Check: Is64BitInstallMode and {fresh}; Flags: ignoreversion']
        if 'data' in e: o.append(f'Source: "..\\stage\\data\\{i}\\*"; DestDir: "{{commonappdata}}\\{e["data"]}"; Components: fx\\{i}; Check: {fresh}; Flags: ignoreversion; Permissions: users-modify')
    o.append('[Icons]')
    for e in FX:
        ico = [x for x in os.listdir('stage/app/' + e['id']) if x.endswith('.ico')]
        o.append(f'Name: "{{group}}\\{e["name"]}"; Filename: "{{app}}\\{e["id"]}\\{e["exe"]}"; ' + (f'IconFilename: "{{app}}\\{e["id"]}\\{ico[0]}"; ' if ico else '') + f"Components: fx\\{e['id']} and apps; Check: Is64BitInstallMode and Fresh('{e['id']}')")
    o += ['[Code]', 'const EffectCount = %d;' % len(FX), 'procedure Effect(I: Integer; var Id, AppId, Version, Data: String);', 'begin', '  case I of']
    for n, e in enumerate(FX): o.append(f"    {n}: begin Id := '{e['id']}'; AppId := '{{{e['appid']}}}'; Version := '{version(e)}'; Data := '{e.get('data', '')}'; end;")
    o += ['  end;', 'end;', '']
    open('installer/effects.iss', 'w', encoding='utf-8-sig').write('\n'.join(o))

def state(want):
    bad = []
    for e in FX:
        k = key(e['appid'])
        if (k is not None) != (want == 'separate'): bad.append(f"{e['name']}: own entry {k}")
        for m, d in VST.items():
            p = d + '\\' + e['vst3']; there = os.path.isfile(p)
            if there != (want != 'none'): bad.append(f"{p}: {'there' if there else 'missing'}")
            if there and want == 'pack' and open(p, 'rb').read() != open('stage/' + m + '/' + e['vst3'], 'rb').read(): bad.append(p + ' differs')
    app = r'C:\Program Files\Diagnostic Music\Pack'
    if want == 'pack':
        for e in FX:
            if not os.path.isfile(f"{app}\\{e['id']}\\{e['exe']}"): bad.append(e['exe'] + ' missing')
    if want == 'none' and os.path.isdir(app) and any(f for _, _, f in os.walk(app)): bad.append('files left in ' + app)
    print('\n'.join(bad) or f'computer in the state "{want}": ok'); sys.exit(1 if bad else 0)

if __name__ == '__main__':
    os.chdir(ROOT); a = sys.argv[1]
    collect() if a == 'collect' else iss() if a == 'iss' else state(sys.argv[2])
