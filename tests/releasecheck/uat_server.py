"""For a person going through UAT-RELEASE-001..014 (tests/release/UAT_checklist.md): a pretend GitHub on 127.0.0.1
and a VinaText (Release build) that asks it instead of api.github.com. Your settings and recent files are put back
when VinaText closes (the isolation of the release tests). View on GitHub opens your browser as usual.

    python tests/releasecheck/uat_server.py --tag v9.9             a newer release           (UAT-RELEASE-001, 004, 005)
    python tests/releasecheck/uat_server.py --tag v2.3             the same version          (002)
    python tests/releasecheck/uat_server.py --tag v1.16            an older release          (003)
    python tests/releasecheck/uat_server.py --tag v9.9 --delay 20  GitHub answers in 20 s     (009, 011, 013)
    python tests/releasecheck/uat_server.py --mode hang            GitHub never answers       (011)
    python tests/releasecheck/uat_server.py --offline              nothing listens: offline   (006)

While it runs, type a new tag (v9.10, v2.3...) and Enter to change what the pretend GitHub answers; empty line: keep.
Every request it receives is printed. Close VinaText to end.
Close your own VinaText first (a second one would hand its file to yours)."""
import os, sys, time, threading, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'release'))
import vt
import mockgithub


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--tag', default='v9.9')
    a.add_argument('--delay', type=float, default=0)
    a.add_argument('--mode', default='ok', choices=['ok', 'hang', '404', '503', '429', 'json', 'draft', 'prerelease', 'badurl'])
    a.add_argument('--offline', action='store_true', help='a port where nothing listens')
    o = a.parse_args()
    server = mockgithub.start()
    server.latest = {'tag': o.tag, 'delay': o.delay, 'mode': o.mode}
    url = server.url
    if o.offline:
        server.stop()
    print('pretend GitHub:', url if not o.offline else 'off (nothing listens on %s)' % url)
    seen = [0]

    def show():
        while not o.offline:
            r = server.requests
            for x in r[seen[0]:]:
                print('%s  %s %s  User-Agent: %s' % (time.strftime('%H:%M:%S'), x.get('method', 'GET'), x['path'], x['headers'].get('user-agent')))
            seen[0] = len(r)
            time.sleep(.5)
    threading.Thread(target=show, daemon=True).start()
    with vt.Isolation() as iso:
        app = vt.App([], env=dict(os.environ, VINATEXT_RELEASE_CHECK_URL=url))
        print('VinaText started; close it to end.')

        def ask():
            for line in sys.stdin:
                tag = line.strip()
                if tag:
                    server.latest = dict(server.latest, tag=tag)
                    print('the pretend GitHub now answers', tag)
        if not o.offline: threading.Thread(target=ask, daemon=True).start()
        app.p.wait()
    if not o.offline: server.stop()
    print('settings put back.')


if __name__ == '__main__':
    main()
