"""Cross-check an uninterrupted verification run against the exact host inputs."""
from pathlib import Path
import math
import struct
import sys


def require(value, message):
    if not value:
        raise ValueError(message)


def verify(records, emulator, inputs, intro=False):
    campaign, length = ('T01', 2) if intro else ('M01', 4)
    briefing = False
    for fault in ('EXC_BAD_ACCESS', 'access_violation', 'signal_handler',
                  'Unhandled C++ exception', 'VK_ERROR_INITIALIZATION_FAILED'):
        require(fault not in emulator, fault)
    require(emulator.count("Booting game 'NOLF10001'") == 1, 'Expected one boot')
    scene = 1
    started = False
    counts = []
    for line in records.splitlines():
        name, event, *pairs = line.split()
        require(scene <= length and name == f'{campaign}S0{scene}', 'Unexpected scene or restart')
        fields = dict(p.split('=', 1) for p in pairs)
        require(fields['failed'] == '0' and fields['gl'] == '0', line)
        n = int(fields['actions'])
        if event == 'begin':
            require(not started and not n, line)
            started = True
            last = 0
            raw = (inputs / f'{campaign.lower()}-{scene}.inputs').read_bytes()
            actions = list(struct.iter_unpack('<4f5I', raw))
            for x, z, yaw, pitch, *keys in actions:
                require(math.isfinite(x+z+yaw+pitch) and abs(x) <= 1 and abs(z) <= 1
                        and abs(pitch) <= 1.5 and max(keys) <= 1, 'Invalid controls')
            if intro and scene == 1:
                require(len(actions) == 1 and actions[0][-1] == 1, 'Expected one skip')
            else:
                require(actions and any(a[0] or a[1] for a in actions), 'No movement')
            if scene == 4:
                require(any(a[4] for a in actions) and any(a[5] for a in actions),
                        'Missing swim controls')
            continue
        require(started, line)
        if event == 'checkpoint':
            if intro and scene == 2 and fields['goal'] == '5261':
                briefing = True
            require(n == last + 512 and n <= len(actions), line)
            last = n
            continue
        require(event == 'passed' and fields['exit'] == '1', line)
        require(n == len(actions) and n - last < 512, line)
        if intro:
            if scene == 2:
                require(briefing and fields['goal'] == '5264', 'Missing briefing transition')
                require(float(fields['pos'].split(',')[1]) < -700, 'Missing elevator descent')
            counts.append(n)
            scene += 1
            started = False
            continue
        require(int(fields['phase']) == (5 if scene == 1 else 1), line)
        if scene == 1:
            require(int(fields['kills']) >= 9, line)
        if scene == 2 and 'searches' in fields:
            require(0 < int(fields['routes']) <= int(fields['searches']), 'Missing pursuit')
        if scene == 2:
            require(int(fields['disarmed']) + int(fields['rescued']) >= 9, line)
        counts.append(n)
        scene += 1
        started = False
    require(scene == length + 1, 'Incomplete mission')
    return counts


if __name__ == '__main__':
    intro = sys.argv[1:2] == ['--intro']
    if intro:
        del sys.argv[1]
    events, log = map(Path, sys.argv[1:3])
    inputs = Path(sys.argv[3]) if len(sys.argv) > 3 else events.parent
    result = verify(events.read_text(), log.read_text(errors='replace'), inputs, intro)
    print('T01 verified' if intro else 'M01 verified', result, sum(result), 'actions')
