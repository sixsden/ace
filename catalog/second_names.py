"""Other names that players know a person by, for the search on the People page.
  python -I -B catalog/second_names.py     checks evidence/second-names.tsv and writes generated/second-names.inc (build_items.py does it too)

A line is: the game's name of the model, the other name, and who says so. A line never adds anybody: it needs a model of a person that Ace
offers already. The build stops at one that is left out (children, people nobody has looked at, unknown models), so none comes back this way."""
import csv, pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import access
HERE = pathlib.Path(__file__).resolve().parent


def check(rows, people, children):
    """[(model, name)], or ValueError for the first line that may not be there."""
    out, seen = [], set()
    for r in rows:
        model, name = r['model'], r['name']
        them = [p for p in people if p.model == model]
        if not them:
            raise ValueError('%s: Ace has nobody with this model' % model)
        if any(not p.key or p.key in access.NOT_LOOKED_AT or any(k in children for l in p.lists.values() for k in l) for p in them):
            raise ValueError('%s: Ace leaves this person out on purpose' % model)
        if not name.strip() or name != name.strip() or not name.isascii() or not name.isprintable() or set(name) & set('"\\') or len(name) > 60:
            raise ValueError('%s: not a name: %r' % (model, name))
        if (model, name.lower()) in seen:
            raise ValueError('%s: the same name twice' % model)
        seen.add((model, name.lower()))
        out.append((model, name))
    return out


def children():
    with open(HERE / 'generated/left-out.tsv', encoding='utf-8', newline='') as f:
        return {r['id'] for r in csv.DictReader(f, delimiter='\t')}


def read():
    with open(HERE / 'evidence/second-names.tsv', encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter='\t', quoting=csv.QUOTE_NONE))


def write():
    names = check(read(), access.people(), children())
    (HERE / 'generated/second-names.inc').write_text('// made by catalog/second_names.py from evidence/second-names.tsv\n' + ''.join('{"%s", "%s"},\n' % n for n in names), encoding='utf-8', newline='\n')
    print('second names:', len(names))


if __name__ == '__main__':
    write()
