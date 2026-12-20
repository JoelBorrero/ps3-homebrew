#!/usr/bin/env python3
"""expansion: PPU instructions per guest instruction run, for Switch Breakout (ticket 028; docs/translator.md,
"Measuring the translated code (028)", and docs/assessment.md, the method of 027).

  python3 tools/expansion.py --breakout <out dir> [--recomp <recomp.py>]

<out dir> is a working folder (made if missing; nothing is written in the repo). Needs the lanes container with
devkitPro's volume (/opt/devkitpro) and ps3dev-opt (/opt/ps3dev), the host's gcc and python3. Steps:

1. builds the patched switch-breakout with devkitA64 (tests/switch-host/xlat_breakout/generate.sh);
2. translates it with this repo's recomp.py --count=words and runs xlat_breakout_count's scripted 600 frames on the
   host, which gives how often each guest word ran and how often each chunk was dispatched. These counts are a
   property of the program, not of the translation, so they are taken from the current recompiler whatever
   --recomp says;
3. translates the same ELF with the recompiler under test (--recomp, default this repo's translator/recomp.py),
   without counters, and compiles it as apps/breakout's guest.c does, with that recompiler's own runtime
   (dirname(recomp)/runtime), ppu-gcc and the app's flags plus -g;
4. reads ppu-objdump -dl --inlines of the object: each PPU instruction of a chunk function is charged to the guest
   word whose '/* <addr>: ... */' comment comes last before its source line (the outermost line in the generated C,
   so inlined guest.h helpers count for the instruction that uses them) and weighted by that word's count.
   Instructions before a chunk's first word (its entry: locals, the switch) or after its last word's block (the
   final write-back and return), or with no line in the generated C at all (unassigned), are weighted by the
   chunk's dispatches. Instructions in a function's cold part (GCC's '.cold' split: the paths to rt_bad_address and
   the other stops, which run only when the program stops) are not charged;
5. prints the totals, the shares charged per dispatch and unassigned, and ends with 'ratio: <float>'. It exits 1 if
   the unassigned share is above 5% (the attribution would not be trusted), 2 on a usage or build error.
Every number is a count, so the output is the same on every run.
"""
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PS3DEV = os.environ.get('PS3DEV', '/opt/ps3dev')
DEVKITPRO = os.environ.get('DEVKITPRO', '/opt/devkitpro')
# apps/breakout/Makefile's CFLAGS with ppu_rules' MACHDEP, plus -g (027's method)
PPU_FLAGS = ['-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-mcpu=cell', '-mhard-float', '-fmodulo-sched',
             '-ffunction-sections', '-fdata-sections', '-g']
UNASSIGNED_MAX = 0.05


def die(msg, code=2):
    print('expansion: %s' % msg, file=sys.stderr)
    sys.exit(code)


def run(cmd, log, env=None):
    with open(log, 'w') as f:
        r = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, env=env)
    if r.returncode != 0:
        with open(log) as f:
            sys.stderr.write(f.read()[-4000:])
        die('failed (%d): %s (log: %s)' % (r.returncode, ' '.join(cmd), log))


HARNESS = r'''/* expansion.py's harness: xlat_breakout_count's 600 frames, then each word's and chunk's count. */
#include "@MAIN@"

#ifndef RT_COUNT_WORDS
#error "needs C generated with recomp.py --count=words"
#endif

static void expansion_dump(void)
{
  const char *path = getenv("EXPANSION_COUNTS");
  FILE *f = path ? fopen(path, "w") : 0;
  if (!f)
    return;
  for (unsigned i = 0; i < rt_count_nwords; i++)
    fprintf(f, "w %llx %llu\n", (unsigned long long)rt_count_word_addr[i], (unsigned long long)rt_count_word[i]);
  for (unsigned i = 0; i < rt_count_nchunks; i++)
    fprintf(f, "c %llx %llu\n", (unsigned long long)rt_count_chunk_addr[i], (unsigned long long)rt_count_chunk[i]);
  fclose(f);
}

__attribute__((constructor)) static void expansion_init(void)
{
  atexit(expansion_dump);
}
'''

GUEST = r'''/* expansion.py: apps/breakout/source/guest.c's shape, with the runtime of the recompiler under test. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#include "@RUNTIME@/runtime.c"

#define main breakout_guest_main
int breakout_guest_main(void);
#include "breakout.c"
#undef main
'''


def counts(out, elf, mapfile):
    d = os.path.join(out, 'count')
    os.makedirs(d, exist_ok=True)
    run([sys.executable, os.path.join(REPO, 'translator', 'recomp.py'), '--count=words', elf,
         os.path.join(d, 'breakout.c'), '--nx-map', mapfile], os.path.join(d, 'recomp.log'))
    with open(os.path.join(d, 'harness.c'), 'w') as f:
        f.write(HARNESS.replace('@MAIN@', os.path.join(REPO, 'tests', 'switch-host', 'xlat_breakout_count', 'main.c')))
    exe = os.path.join(d, 'run')
    run(['gcc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-I', os.path.join(REPO, 'engine', 'include'),
         '-I', d, os.path.join(d, 'harness.c'), '-lm', '-o', exe], os.path.join(d, 'build.log'))
    path = os.path.join(d, 'counts.txt')
    env = dict(os.environ, EXPANSION_COUNTS=path)
    env.pop('BREAKOUT_TIMING', None)
    run([exe], os.path.join(d, 'run.log'), env)
    words, chunks = {}, {}
    with open(path) as f:
        for line in f:
            k, a, n = line.split()
            (words if k == 'w' else chunks)[int(a, 16)] = int(n)
    if not words or not chunks:
        die('no counts from the harness (%s)' % path)
    return words, chunks


def objdump(out, elf, mapfile, recomp):
    d = os.path.join(out, 'ppu')
    os.makedirs(d, exist_ok=True)
    gen = os.path.join(d, 'breakout.c')
    run([sys.executable, recomp, elf, gen, '--nx-map', mapfile], os.path.join(d, 'recomp.log'))
    runtime = os.path.join(os.path.dirname(os.path.abspath(recomp)), 'runtime')
    with open(os.path.join(d, 'guest.c'), 'w') as f:
        f.write(GUEST.replace('@RUNTIME@', runtime))
    gcc = os.path.join(PS3DEV, 'ppu', 'bin', 'ppu-gcc')
    objd = os.path.join(PS3DEV, 'ppu', 'bin', 'ppu-objdump')
    for tool in (gcc, objd):
        if not os.access(tool, os.X_OK):
            die('no %s (mount ps3dev-opt at /opt; see docs/toolchain.md)' % tool)
    obj = os.path.join(d, 'guest.o')
    run([gcc] + PPU_FLAGS + ['-I', d, '-c', os.path.join(d, 'guest.c'), '-o', obj], os.path.join(d, 'build.log'))
    dis = os.path.join(d, 'guest.dis')
    run([objd, '-dl', '--inlines', obj], dis)
    return gen, dis


def lines_of(gen):
    """{line number of the generated C: ('word', chunk, addr) | ('entry', chunk) | ('tail', chunk)} for the lines
    inside chunk functions."""
    with open(gen) as f:
        text = f.read().split('\n')
    where = {}
    chunk_re = re.compile(r'^static void chunk_([0-9a-f]+)\(guest_cpu \*cpu\)')
    word_re = re.compile(r'^  /\* ([0-9a-f]+): [0-9a-f]{8} ')
    i = 0
    while i < len(text):
        m = chunk_re.match(text[i])
        if not m:
            i += 1
            continue
        chunk = int(m.group(1), 16)
        j = i + 1
        body = []
        while j < len(text) and text[j] != '}':
            body.append(j)
            j += 1
        last = None  # index in body of the last word comment
        for k, n in enumerate(body):
            if word_re.match(text[n]):
                last = k
        tail_from = len(body)
        if last is not None:  # the last word's block ends at its first line '  }' or '  ;' or its stop
            for k in range(last + 1, len(body)):
                t = text[body[k]]
                if t in ('  }', '  ;') or t.startswith('  rt_unsupported('):
                    tail_from = k + 1
                    break
        cur = None
        for k, n in enumerate(body):
            m2 = word_re.match(text[n])
            if m2:
                cur = int(m2.group(1), 16)
            if k >= tail_from:
                where[n + 1] = ('tail', chunk)
            elif cur is None:
                where[n + 1] = ('entry', chunk)
            else:
                where[n + 1] = ('word', chunk, cur)
        where[i + 1] = ('entry', chunk)  # the function's own line (prologue)
        where[j + 1] = ('tail', chunk)   # its closing brace (epilogue)
        i = j + 1
    return where


STOP_RE = re.compile(r'\b(rt_bad_address|rt_stop_dispatch|rt_unsupported|rt_fatal)\s*\(')


def stop_lines(path):
    """The numbers of the lines of a source file that call a stop (_Noreturn: it ends the program)."""
    with open(path) as f:
        return set(i + 1 for i, t in enumerate(f)
                   if STOP_RE.search(t) and not t.lstrip().startswith(('/*', '*', '_Noreturn')))


def attribute(gen, dis):
    """Two attributions of the chunk functions' PPU instructions, each {(chunk, place): instructions} with place a
    guest word's address, 'entry', 'tail' or 'unassigned'. Data in .text (.long: a jump table) is skipped.

    027: each instruction's innermost source line; an instruction whose line is not in the generated C (an inlined
    guest.h helper) goes with the instruction before it in the function. This is 027's method, which the target is
    stated in.
    inlines: the outermost line in the generated C of each instruction's inline chain, so a helper's instructions go
    with the guest instruction that uses them. Instructions in a cold part of a function, or whose innermost line
    calls a stop (rt_bad_address, rt_stop_dispatch, rt_unsupported, rt_fatal: code that runs only when the program
    stops), are not charged; their number is returned as the third value."""
    where = lines_of(gen)
    genname = os.path.basename(gen)
    stops = {}
    fn_re = re.compile(r'^[0-9a-f]+ <\.?(\S+)>:$')
    loc_re = re.compile(r'^(inlined by )?(/\S+):(\d+)(?: \(discriminator \d+\))?(?: \(\S+\))?$')
    insn_re = re.compile(r'^\s+[0-9a-f]+:\t([0-9a-f]{2} ){4}\t(\S+)')
    m027, minl = {}, {}
    cold = 0
    fn = None
    chain = []    # the source lines of the current instruction, innermost first
    pending = []  # the lines objdump printed since the last instruction
    prev = None   # 027: the place of the instruction before
    with open(dis) as f:
        for line in f:
            line = line.rstrip('\n')
            m = fn_re.match(line)
            if m:
                fn, chain, pending, prev = m.group(1), [], [], None
                continue
            m = loc_re.match(line)
            if m:
                pending.append((m.group(2), int(m.group(3)), bool(m.group(1))))
                continue
            m = insn_re.match(line)
            if not m or m.group(2).startswith('.'):  # not an instruction, or data (.long: a jump table in .text)
                continue
            if pending:  # objdump prints only the lines that changed: a lone 'inlined by' keeps the innermost
                if pending[0][2] and chain:
                    pending = [chain[0] + (False,)] + pending
                chain, pending = [(f, n) for f, n, _i in pending], []
            m = re.match(r'^chunk_([0-9a-f]+)((?:\.\w+)*)$', fn or '')
            if not m:
                continue
            chunk = int(m.group(1), 16)

            def place_of(file, ln):
                w = where.get(ln) if os.path.basename(file) == genname else None
                if w is None or w[1] != chunk:
                    return None
                return w[2] if w[0] == 'word' else w[0]
            # 027's method
            p = place_of(*chain[0]) if chain else None
            if p is None:
                p = prev if prev is not None else 'unassigned'
            prev = p
            m027[(chunk, p)] = m027.get((chunk, p), 0) + 1
            # the inline-aware method
            if '.cold' in m.group(2):
                cold += 1
                continue
            if chain:
                f0, n0 = chain[0]
                if f0 not in stops:
                    stops[f0] = stop_lines(f0) if os.path.isfile(f0) else set()
                if n0 in stops[f0]:
                    cold += 1
                    continue
            p = 'unassigned'
            for file, ln in reversed(chain):  # the outermost line in the generated C
                if os.path.basename(file) == genname:
                    p = place_of(file, ln) or 'unassigned'
                    break
            minl[(chunk, p)] = minl.get((chunk, p), 0) + 1
    return m027, minl, cold


def weigh(placed, words, chunks):
    """({kind: dynamic count}, {kind: static count}) with kind word, entry, tail or unassigned. Words are weighted
    by how often they ran, the rest by the chunk's dispatches."""
    dyn = {'word': 0, 'entry': 0, 'tail': 0, 'unassigned': 0}
    static = dict.fromkeys(dyn, 0)
    for (chunk, place), n in placed.items():
        if chunk not in chunks:
            die('chunk_%x is not in the counted translation' % chunk)
        kind = place if isinstance(place, str) else 'word'
        weight = chunks[chunk] if isinstance(place, str) else words.get(place, 0)
        dyn[kind] += n * weight
        static[kind] += n
    return dyn, static


def report(title, placed, words, chunks, guest):
    dyn, static = weigh(placed, words, chunks)
    total = sum(dyn.values())
    if total == 0:
        die('nothing counted')
    print('%s: %d PPU instructions static, %d run' % (title, sum(static.values()), total))
    for kind in ('word', 'entry', 'tail', 'unassigned'):
        print('  %s: %d static, %d run (%.2f%%)' % (kind, static[kind], dyn[kind], 100.0 * dyn[kind] / total))
    return total / float(guest), dyn['unassigned'] / float(total)


def main(argv):
    args = argv[1:]
    out = recomp = None
    while args:
        if args[0] == '--breakout' and len(args) > 1:
            out, args = args[1], args[2:]
        elif args[0] == '--recomp' and len(args) > 1:
            recomp, args = args[1], args[2:]
        else:
            die('usage: python3 tools/expansion.py --breakout <out dir> [--recomp <recomp.py>]')
    if out is None:
        die('usage: python3 tools/expansion.py --breakout <out dir> [--recomp <recomp.py>]')
    recomp = os.path.abspath(recomp or os.path.join(REPO, 'translator', 'recomp.py'))
    if not os.path.isfile(recomp):
        die('no recompiler at %s' % recomp)
    out = os.path.abspath(out)
    if not os.access(os.path.join(DEVKITPRO, 'devkitA64', 'bin', 'aarch64-none-elf-gcc'), os.X_OK):
        die('no devkitA64 at %s (mount the devkitpro-opt volume; see docs/switch-toolchain.md)' % DEVKITPRO)
    build = os.path.join(out, 'build')
    os.makedirs(build, exist_ok=True)
    run(['bash', os.path.join(REPO, 'tests', 'switch-host', 'xlat_breakout', 'generate.sh'), build],
        os.path.join(out, 'generate.log'))
    elf = os.path.join(build, 'src', 'switch-breakout.elf')
    mapfile = os.path.join(build, 'src', 'build', 'switch-breakout.map')
    words, chunks = counts(out, elf, mapfile)
    gen, dis = objdump(out, elf, mapfile, recomp)
    m027, minl, cold = attribute(gen, dis)
    guest = sum(words.values())
    if guest == 0:
        die('nothing counted')
    print('recompiler: %s' % recomp)
    print('guest instructions run: %d (%d words, %d chunks, %d dispatches)' % (
        guest, len(words), len(chunks), sum(chunks.values())))
    r_inl, s_inl = report('inline-aware attribution', minl, words, chunks, guest)
    print('  not charged (cold parts and stop paths): %d static' % cold)
    print('  ratio (inline-aware): %.2f' % r_inl)
    r027, s027 = report("027's attribution", m027, words, chunks, guest)
    print('unassigned share: %.4f' % s027)
    print('ratio: %.2f' % r027)
    if max(s027, s_inl) > UNASSIGNED_MAX:
        print('expansion: an unassigned share is above %.0f%%' % (100 * UNASSIGNED_MAX), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
