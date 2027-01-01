"""Do the tests notice a mistake? Puts one mistake at a time into a COPY of src and runs the tests: they have to fail.
  python -I -B test/break_it.py LIBS WORK [parts of names]     WORK: a folder for the copy and the build"""
import concurrent.futures as cf, pathlib, shutil, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE))
import make_numbers
LIBS, WORK = (pathlib.Path(a).resolve() for a in sys.argv[1:3])
LOW = subprocess.IDLE_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW
SRC, B = WORK / 'src', WORK / 'build'
# That nothing is made during a save is looked at twice (maker.cpp and copier.cpp), so taking one of them out changes nothing: not in the list
MISTAKES = [ # name, file, what stands there, what stands there instead
    ('the id is written first', 'copier.cpp', 'for (std::size_t i = 0; i < j.writes.size(); ++i) if (!put(j, i)) return false;', 'for (std::size_t i = j.writes.size(); i-- > 0;) if (!put(j, i)) return false;'),
    ('the place is not looked at before a write', 'copier.cpp', 'if (!still_there(j, j.was)) return no("not written: the place has changed");', ''),
    ('nothing is read back', 'copier.cpp', 'if (!n_.read_memory(w.at, &is, w.bytes) || is != w.now) return no("read back wrong");', ''),
    ('the old number is not put back', 'copier.cpp', 'if (id != j.was && !n_.write_memory(j.at, &j.was, 4)) continue;', 'if (id != j.was) return true;'),
    ('the listed piece is not compared', 'copier.cpp', 'if (const std::string x = difference(listed, want); !x.empty())', 'if (const std::string x = difference(listed, want); false)'),
    ('a known number is not compared', 'copier.cpp', 'if (known == Got::Yes) return fits(there, p) ? ""', 'if (known == Got::Yes) return true ? ""'),
    ('the stored copy is not compared', 'copier.cpp', 'std::string d = difference(copy, p.original);', 'std::string d;'),
    ('not blocked after an error inside the game', 'copier.cpp', '        blocked_ = true;\n', ''),
    ('the average color stays', 'copier.cpp', 'v.color = 0; // the average', '// the average'),
    ('children are not refused', 'copier.cpp', 'if (for_a_child(o))', 'if (false)'),
    ('marked pieces are not refused', 'copier.cpp', 'if (marked(o))', 'if (false)'),
    ('hats are not refused', 'copier.cpp', 'if (among(kHats, want.category))', 'if (false)'),
    ('pictures of a farther template are not looked at', 'copier.cpp', 'if (all.files != v.files && !whole_)', 'if (false)'),
    ('a palette on a piece with a pattern', 'copier.cpp', 'if (want.pattern) return "This piece has a pattern, and', 'if (false) return "This piece has a pattern, and'),
    ('the lender is not looked at', 'copier.cpp', 'if (lender.palette != c.palette)', 'if (false)'),
    ('the list may be full', 'copier.cpp', 'if (!r.enough(kRoom))', 'if (false)'),
    ('too few places are not refused', 'maker.cpp', 'else if (n.needed > n.free)', 'else if (false)'),
    ('the numbers of the game are not looked at', 'maker.cpp', '(options_.of_the_game && options_.of_the_game(id)) || (had', '(had'),
    ('the first ones stay when a later one fails', 'maker.cpp', '    while (!done_.empty()) {\n        const Outcome o = copier_->pending()', '    while (false) {\n        const Outcome o = copier_->pending()'),
    ('what is in use may be removed', 'maker.cpp', 'if (!holds(mine, m.id) && !(holds(his', 'if (!(holds(his'),
    ('a load in between is not noticed', 'maker.cpp', 'if (live_.loads() != loads_) { copier_->forget(); (void)write_book({}); return finish', 'if (false) { copier_->forget(); return finish'),
    ('it does not wait for the Session', 'maker.cpp', 'live_.saving() || (options_.wait && options_.wait()))', 'live_.saving())'),
    ('no word after a stop in the middle', 'maker.cpp', '(void)write_book(running);', ''),
    ('a line of the file is believed', 'maker.cpp', 'if (read && !in.fail() && id && id == id_of(c) &&', 'if (in && id &&'),
    ('people are not let go', 'maker.cpp', 'try { live_.release(l.request); } catch (...) {}', '{}'),
    ('the three numbers do not count', 'piece_id.cpp', 'c.palette ? c.numbers : std::array', 'false ? c.numbers : std::array'),
    ('a made piece counts as one of the game', 'menu.cpp', '.id != id) return false;', '.id != id) return true;'),
    ('glasses may be made', 'menu.cpp', 'if (place == 1 || i.kind_name == "Glasses")', 'if (false)'),
    ('underwear takes any pattern', 'menu.cpp', 'if (c.pattern && is_underwear(i) && !(covers && covers(c.original, c.pattern)))', 'if (false)'),
    ('the numbers of the scan are not looked at', 'menu.cpp', '|| std::binary_search(std::begin(kScan), std::end(kScan), id)', '|| (std::size(kScan) == 1 && kScan[0] == id)'),
    ('the copy of the file is not read', 'maker.cpp', 'for (const char* end : {"-made.txt", "-made-copy.txt"}) {\n', 'for (const char* end : {"-made.txt"}) {\n'),
    ('a place is emptied though the file can not be written', 'maker.cpp', 'if (!write_book({})) return refuse(', 'if (false) return refuse('),
    ('the line running stays after a load', 'maker.cpp', '{ copier_->forget(); (void)write_book({}); return finish(How::Failed, "A save', '{ copier_->forget(); return finish(How::Failed, "A save'),
    ('an alarm though everything is whole', 'maker.cpp', 'return finish(How::Failed, why_ + left());', 'return broken(why_ + left());'),
    ('an unreadable place counts as empty', 'copier.cpp', 'return is && *is != id;', 'return !is || *is != id;'),
    ('something else under the number is not noticed', 'maker.cpp', 'l.why = copier_->other_inside(who, there, l.id, c);', 'l.why.clear();'),
    ('unreadable clothes count as worn', 'maker.cpp', 'return refuse(free ? "An outfit', 'return refuse(true ? "An outfit'),
    ('a made piece keeps its place', 'steps.cpp', 'places += std::all_of(', 'places += false && std::all_of('),
    ('pieces without a slot are forgotten', 'steps.cpp', '|| same_kind(m.id))', '|| (false && same_kind(m.id)))'),
    ('what came off does not go on again', 'steps.cpp', 'if (!off_done_) return done(', 'if (true) return done('),
    ('a load between the steps is not noticed', 'steps.cpp', 'if (session_.game().loads() != loads_) {', 'if (false) {'),
    ('Undo does not make the piece again', 'steps.cpp', 'for (const uint32_t k : session_.undo_needs(who)) if', 'for (const uint32_t k : std::vector<uint32_t>{}) if'),
    ('the marked list is not used', 'menu.cpp', 'if (std::find(std::begin(kNot), std::end(kNot), c.original) != std::end(kNot))', 'if (false)'),
    ('eyes: only the versions of the pair itself change', 'copier.cpp', 'for (auto* l : {&want.versions, &more}) for (auto& v : *l) if (v.files[1])', 'for (auto* l : {&want.versions}) for (auto& v : *l) if (v.files[1])'),
    ('eyes: only 44e21c90 changes', 'copier.cpp', 'if (v.files[1]) v.files[1] = c.picture;', 'if (v.files[1] && v.id == kEyesBase) v.files[1] = c.picture;'),
    ('eyes: the iris they have is made again', 'copier.cpp', 'if (now->files[1] == c.picture) return kSameEyes;', ''),
    ('eyes: made without whole copies', 'copier.cpp', 'if (c.picture && !out.whole()) return', 'if (false) return'),
    ('eyes: the file does not say the iris', 'maker.cpp', 'c.picture ? " " + hex(c.picture, 16) : ""', 'false ? " " + hex(c.picture, 16) : ""'),
    ('eyes: not found out from the iris in the place', 'maker.cpp', 'if (iris(picture)) {', 'if (false) {'),
    ('eyes: any piece takes an iris', 'menu.cpp', 'if (i.kind_name != kEyesKind || i.animal || table.layer(c.original).id != kEyes) return', 'if (false) return'),
    ('eyes: any number is an iris', 'menu.cpp', 'if (!iris(c.picture)) return', 'if (false) return'),
]


def low(*cmd): return subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors='replace', creationflags=LOW, cwd=HERE)


def notices():
    more = {'maker_test': [], 'session_test': [LIBS / 'hash/generated/ace-hash.bin', LIBS / 'catalog/generated/ace-items.bin', HERE.parent / 'patterns/generated/ace-patterns.bin', B / 'scan-numbers.txt']}
    (B / 'scan-numbers.txt').write_text('\n'.join('%08x' % x for x in sorted(set().union(*make_numbers.scan(HERE.parent / 'scan/ace-index')))), encoding='ascii')
    jobs = [(t, p) for t in more for p in low(B / f'{t}.exe', B / 'run/list', 'list', *more[t]).stdout.split()]
    assert len(jobs) > 40, jobs
    bad = []
    def one(j):
        if bad: return
        try: r = subprocess.run([str(B / f'{j[0]}.exe'), str(B / f'run/{j[0]}-{j[1]}'), j[1], *map(str, more[j[0]])], capture_output=True, text=True, errors='replace', creationflags=LOW, timeout=120)
        except subprocess.TimeoutExpired: bad.append(f'{j[1]}: it hangs'); return
        if r.returncode or 'FAILED' in r.stdout: bad.append(next((x for x in r.stdout.splitlines() if x.startswith('FAILED')), f'{j[1]}: code {r.returncode}')[:170])
    with cf.ThreadPoolExecutor(4) as pool: list(pool.map(one, jobs))
    return bad


missed = []
todo = [m for m in MISTAKES if (len(sys.argv) < 4 or any(x in m[0] for x in sys.argv[3:]))]
for name, file, was, now in [('no mistake', None, None, None)] + todo:
    if SRC.exists(): shutil.rmtree(SRC)
    shutil.copytree(HERE / 'src', SRC, copy_function=shutil.copyfile) # new times, or ninja keeps the last mistake
    if file:
        text = (SRC / file).read_text('utf8')
        if text.count(was) != 1: sys.exit(f'{name}: the place in {file} is there {text.count(was)} times')
        (SRC / file).write_text(text.replace(was, now), 'utf8', newline='\n')
    for cmd in (['cmake', '-S', HERE, '-B', B, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DACE_MAKER_TESTS=ON', f'-DACE_LIBS={LIBS.as_posix()}', f'-DMAKER_SRC={SRC.as_posix()}', '-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /wd4100 /wd4189 /wd4702 /wd4127 /wd4505 /wd4101'], ['cmake', '--build', B, '--parallel', '4']):
        r = low(*cmd)
        if r.returncode: sys.exit(f'{name}: does not build\n' + '\n'.join(x[:300] for x in r.stdout.splitlines() if 'error' in x)[:2000])
    bad = notices()
    good = bool(bad) == bool(file)
    if not good: missed.append(name)
    print(('ok      ' if good else 'NOT OK  ') + name + (': ' + bad[0] if bad else ''), flush=True)
print(f'{len(todo) - len([m for m in missed if m != "no mistake"])} of {len(todo)} mistakes were noticed')
if missed: sys.exit(1)
