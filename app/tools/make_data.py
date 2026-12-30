"""Writes src/sliders.inc (names and steps of the 35 body sliders). test/demo-items.tsv (names for the test pictures) is not made here.
Run: python -I -B app/tools/make_data.py"""
import json, pathlib, sys
sys.dont_write_bytecode = True
app = pathlib.Path(__file__).resolve().parents[1]
root = app.parent
sliders = json.load(open(root / 'ref/save-garage/engine/bodysliders.json', encoding='utf-8'))['sliders']
# The first page is the draft's, weight on the left and muscle on the right; the rest follows in the same way.
first = ['Weight: belly', 'Muscle: chest', 'Weight: chest', 'Muscle: biceps', 'Weight: thigh', 'Muscle: shoulder', 'Weight: neck',
         'Muscle: back', 'Weight: hip', 'Muscle: thigh', 'Weight: calf', 'Muscle: calf', 'Weight: butt', 'Muscle: belly',
         'Weight: shoulder', 'Muscle: forearm', 'Weight: back', 'Muscle: triceps']
second = ['Weight: forearm', 'Muscle: neck', 'Weight: upper arm', 'Muscle: upper arm', 'Weight: obliques', 'Muscle: obliques',
          'Belly: roundness', 'Muscle: hip', 'Butt: shape', 'Muscle: butt', 'Hip: height', 'Thigh: upper width',
          'Chest: height', 'Chest: volume', 'Chest: lift', 'Breasts: spacing', 'Breasts: plastic']
by = {s['name']: s for s in sliders}
order = first + second
assert sorted(order) == sorted(by) and len(order) == 35, set(by) ^ set(order)
rows = ['// Made by tools/make_data.py from ref/save-garage/engine/bodysliders.json. {name, slider id, number of steps, value of each step}']
for name in order:
    s = by[name]
    values = [v for v, _ in s['opts']]
    assert values == sorted(values) and len(values) <= 21
    rows.append('{"%s", 0x%sU, %d, {%s}},' % (name, s['id'].upper(), len(values), ', '.join('%sf' % float(v) for v in values)))
(app / 'src/sliders.inc').write_text('\n'.join(rows) + '\n', encoding='ascii', newline='\n')
print(len(rows) - 1, 'sliders')
