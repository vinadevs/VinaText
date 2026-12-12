"""smoke.py: opens a comparison of two fixture files in a Debug VinaText, prints its state, saves a screenshot."""
import os, sys, time, tempfile
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T

TMP = tempfile.gettempdir()
IN = os.path.join(TMP, 'VinaText.Test.Compare.In.txt')
OUT = os.path.join(TMP, 'VinaText.Test.Compare.Out.txt')


def run(app, *lines):
    open(IN, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    if os.path.exists(OUT): os.remove(OUT)
    T.send(app.main, T.THEME, 24, 0)
    return open(OUT, encoding='utf-8').read().split('\n---\n')[:-1] if os.path.exists(OUT) else None


def main():
    d = os.path.join(TMP, 'vt_compare_smoke')
    os.makedirs(d, exist_ok=True)
    a, b = os.path.join(d, 'left.cpp'), os.path.join(d, 'right.cpp')
    left = ['#include <stdio.h>', '', '// total of the values', 'int total(int* v, int n)', '{', '    int sum = 0;', '    for (int i = 0; i < n; ++i) sum += v[i];', '    return sum;', '}', '']
    left += ['int unchanged_%d() { return %d; }' % (i, i) for i in range(40)]
    left += ['int main()', '{', '    int v[] = { 1, 2, 3 };', '    printf("%d\\n", total(v, 3));', '    return 0;', '}']
    right = list(left)
    right[5] = '    long sum = 0;'
    right.insert(9, '/* added comment */')
    del right[30]
    right[-3] = '    printf("total = %d\\n", total(v, 3));'
    open(a, 'w', newline='\r\n').write('\n'.join(left) + '\n')
    open(b, 'w', newline='\n').write('\n'.join(right) + '\n')
    app = T.App([a])
    try:
        time.sleep(1)
        print(run(app, 'clipboard\t' + os.path.join(TMP, 'VinaText.Test.Clipboard.txt'), 'compare\t%s\t%s' % (a, b)))
        time.sleep(2)
        r = run(app, 'state')
        print(r[0] if r else r)
        for i in range(0, 12):
            print(run(app, 'line\t1\t%d' % i)[0].replace('\n', ' | '))
        print(run(app, 'styles\t0\t5', 'styles\t1\t3'))
        shot = os.path.join(TMP, 'vt_compare_smoke.png')
        T.grab(app.mdi(), shot)
        print('shot', shot)
        print(run(app, 'exec\t%d' % 37503, 'state')[1][:400])   # unified
        T.grab(app.mdi(), os.path.join(TMP, 'vt_compare_smoke_unified.png'))
        # a live theme change: the viewer follows it
        T.send(app.main, T.THEME, 9, 1); time.sleep(1.5)
        T.grab(app.mdi(), os.path.join(TMP, 'vt_compare_smoke_unified_dark.png'))
        run(app, 'exec\t%d' % 37502)   # side by side
        time.sleep(.5)
        T.grab(app.mdi(), os.path.join(TMP, 'vt_compare_smoke_dark.png'))
        T.send(app.main, T.THEME, 9, 0); time.sleep(1)
    finally:
        app.close()


if __name__ == '__main__':
    main()
