"""Writes preview.yaml, what Tessera's bench shows the plugin with: invented sockets over two days. The hours are
written back from the moment the bench runs. `--at 22:39` puts the peaks where they are at that time of day."""
import argparse
import math
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument('--at', default='20:40')
parser.add_argument('--out', default=str(Path(__file__).parent.parent / 'preview.yaml'))
args = parser.parse_args()
hour, minute = map(int, args.at.split(':'))

# name, id, behind which, watts now, kWh of an hour
def bump(h, at, wide, high):
    return high * math.exp(-((h - at) / wide) ** 2)

SOCKETS = [
    ('Computer', 'computer', None, 96, lambda h: 0.01 + bump(h, 10.5, 2.2, .14) + bump(h, 15, 2, .16) + bump(h, 20.5, 1.2, .1)),
    ('TV corner', 'tv_corner', None, 142, lambda h: 0.02 + bump(h, 20.5, 1.9, .15) + bump(h, 7, .8, .06)),
    ('Television', 'television', 'tv_corner', 118, lambda h: 0.004 + bump(h, 20.5, 1.8, .12) + bump(h, 7, .8, .045)),
    ('Fridge', 'fridge', None, 0, lambda h: .042 + .012 * math.sin(h * 1.7)),
    ('Washing machine', 'washing_machine', None, 0, lambda h: {9: .62, 10: .31, 11: .04}.get(h, 0)),
    ('Dishwasher', 'dishwasher', None, 1180, lambda h: {13: .74, 14: .38, 20: .52}.get(h, 0)),
    ('Coffee machine', 'coffee_machine', None, 1, lambda h: {6: .05, 7: .13, 10: .06, 13: .07, 16: .05}.get(h, 0)),
    ('Fan', 'fan', None, None, lambda h: 0),
]
lines = ['# What Tessera\'s bench shows the plugin with: invented sockets. Written by tests/make_preview.py.', 'tiles:',
         '  - { tile: day, name: Energy, options: { price: 0.3 }, sizes: [full, 4x3, 3x3, 4x2, 2x2, 1x2, 2x1, 1x1, 2x3] }',
         '  # A socket, the same again, one o\'clock in the ring, and the day before.',
         '  - { tile: day, name: Taps, options: { price: 0.3 }, sizes: [full], then: [[0.7, 0.45], [0.35, 0.2], [0.27, 0.5], [0.89, 0.15]] }',
         '  - { tile: day, name: No price, sizes: [full] }',
         'cards:', '  - { card: day, title: Energy }', 'commands:', '  "energy/get_prefs":', '    energy_sources: []', '    device_consumption:']
for name, key, behind, watts, _ in SOCKETS:
    more = f', included_in_stat: sensor.{behind}_energy' if behind else ''
    more += f', stat_rate: sensor.{key}_power' if watts is not None else ''
    lines.append(f'      - {{ stat_consumption: sensor.{key}_energy, name: {name}{more} }}')
lines += ['  "recorder/statistics_during_period":']
for name, key, behind, watts, used in SOCKETS:
    lines.append(f'    sensor.{key}_energy:')
    for back in range(hour + 24, -1, -1):
        h = (hour - back) % 24
        kwh = used(h) * (minute / 60 if back == 0 else 1) * (1 if back <= hour else .8 + .4 * math.sin(h * 2.3) ** 2)
        at = '{epoch}' if back == 0 else f'{{epoch-{back}h}}'
        lines.append(f'      - {{ start: "{at}", change: {kwh:.3f} }}')
lines += ['  "history/history_during_period":']
for name, key, behind, watts, _ in SOCKETS:
    if watts is not None:
        lines.append(f'    sensor.{key}_power: [{{ s: "{watts}", a: {{ unit_of_measurement: W }}, lu: 1 }}]')
lines.append('time_zone: Europe/Amsterdam')
Path(args.out).write_text('\n'.join(lines) + '\n', encoding='utf-8')
print(args.out, len('\n'.join(lines)), 'bytes')
