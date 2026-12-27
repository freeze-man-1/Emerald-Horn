"""Refuses anything that contains the game: run before every commit and release.

    python tools/check_no_game_data.py            files git knows about
    python tools/check_no_game_data.py FOLDER     every file in a folder

Turn it on for your copy of the repository:  git config core.hooksPath .githooks
"""
import pathlib
import re
import subprocess
import sys
import zlib

FORBIDDEN = {'.bin', '.iso', '.cue', '.img', '.chd', '.pce', '.bram', '.pcec', '.trc', '.ram', '.jsonl', '.xdelta', '.wav', '.zip', '.7z', '.rar'}
THE_PLAYERS_OWN = ('conversation-log.txt',)       # made of the game's words while somebody plays
WRITTEN_OUT = 'game-scripts'                      # the folder that F1 > Mods > "Write out the game's scripts" fills
PROGRAMS = {'.exe', '.dll'}                       # fine in a release, not in the repository
SIGNS = {
    'the start of a PC Engine disc': b'PC Engine CD-ROM SYSTEM',
    'the item prices from the disc': bytes.fromhex('0064c858dca0584884b80058'),
    'a System Card': b'PC ENGINE SUPER',
    'recompiled game code': b'captured_' + b'part_',
    'a bounded code capture': b'"code_' + b'capture"',
}
# Checksums of item names. A few in a guide are fine, a whole list is the game's.
ITEM_NAMES = set(map(int, """
12471892 12711891 15422499 143051192 157143384 165031459 178949908 240418579 245956383
284353059 365260862 605066015 659466764 681320445 741204279 791589799 806163241 851090844
939985335 967526200 968985179 973337049 981795391 1026894749 1084511770 1085735472 1101627046
1164447631 1172008674 1266269177 1278794912 1298495074 1314970911 1354548030 1407258208 1464598316
1532670677 1631424293 1652554343 1679009298 1707580598 1777104524 1825543780 1942479215 1981477588
2082993458 2100079160 2113354305 2220169824 2326667143 2335452115 2396670405 2416748693 2475725150
2519073030 2552717199 2579597469 2718473475 2773971435 2838654625 2862937799 2902959380 3104711369
3114145156 3236882293 3333150200 3453731566 3455859574 3463459263 3489369029 3563842000 3600005581
3677077497 3719770391 3759040315 3763721535 3770286984 3812740514 3823751762 3877995918 3898243665
3934709295 3955896741 3962840560 3972732385 4050215077 4077618929 4118319405 4128101681 4170755044
4173034147 4245105317 4270469897 4293204524
""".split()))
CODE = re.compile(rb'<(0[0-9a-f]|1[0-9a-f])>')   # how tools/list_text.py prints dialogue


def problems(path, release):
    suffix = path.suffix.lower()
    if suffix in FORBIDDEN:
        return [f'{suffix} files can hold the game']
    if path.name.startswith(THE_PLAYERS_OWN):
        return ['what people said while somebody played. This file stays with the player']
    if WRITTEN_OUT in path.parts or (suffix == '.js' and path.read_bytes().count(b'\nreplace("') > 30):
        return ["the game's own scripts. They stay with the player"]
    data = path.read_bytes()
    if suffix in PROGRAMS or data.startswith(b'\x7fELF'):          # Linux programs have no ending
        if not release:
            return ['programs do not belong in the repository']
        # The version without game code is about 10 MB, the recompiled one more than 20.
        return ['this program is so large that it must hold recompiled game code'] if len(data) > 12_000_000 else []
    found = [what for what, sign in SIGNS.items() if sign in data and path.name != 'check_no_game_data.py']
    text = data.decode('utf-8', 'replace')
    words = re.findall(r"[A-Z][A-Za-z']+(?: [A-Z][A-Za-z']+){0,3}", text)
    names = {zlib.crc32(' '.join(w.split()[i:j]).encode()) for w in words for i in range(4) for j in range(i + 1, 5)} & ITEM_NAMES
    if len(names) > 25:
        found.append(f'{len(names)} item names, which looks like a list from the disc')
    # Files for translators: those for sharing have a number instead of the English, and no comments.
    if suffix in ('.po', '.pot') and re.search(rb'msgctxt "(?!port")[^"]*"\s+msgid "(?!#[0-9a-f]{16}")', data):
        found.append('texts of the game in a language file. The launcher makes copies for sharing')
    if len(CODE.findall(data)) > 400:
        found.append('a lot of game dialogue')
    return found


def main():
    if len(sys.argv) > 2:
        raise SystemExit(__doc__)
    release = len(sys.argv) == 2
    if release:
        files = [p for p in pathlib.Path(sys.argv[1]).rglob('*') if p.is_file()]
    else:
        top = pathlib.Path(subprocess.check_output(['git', 'rev-parse', '--show-toplevel'], text=True).strip())
        names = subprocess.check_output(['git', 'ls-files', '-z'], cwd=top).decode().split('\0')
        files = [top / n for n in names if n and (top / n).is_file()]
    bad = [(p, what) for p in files for what in problems(p, release)]
    for path, what in bad:
        print(f'STOP {path}: {what}')
    if bad:
        raise SystemExit('Nothing was committed or packed. Take these files out first.')
    print(f'{len(files)} files checked, no game data')


if __name__ == '__main__':
    main()
