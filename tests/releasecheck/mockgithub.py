"""A mock of GET /repos/vinadevs/VinaText/releases/latest on 127.0.0.1, for the release check tests.

    server = mockgithub.start()            # a free port; server.port, server.url
    server.latest = {'tag': 'v9.9'}        # what /latest answers (see LATEST below); other paths: fixed cases
    server.requests                        # every request received: method, path, headers (lower case), body
    server.stop()

Nothing here connects anywhere: VinaText is pointed at it with the test switch (see doc/dev/release_checker.md)."""
import json
import socket
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PAGE = 'https://github.com/vinadevs/VinaText/releases/tag/'


def release(tag, url=None, draft=False, prerelease=False, name=None, date='2026-12-26T01:01:00Z'):
    return json.dumps({
        'url': 'https://api.github.com/repos/vinadevs/VinaText/releases/1', 'html_url': url or PAGE + tag, 'tag_name': tag,
        'name': name if name is not None else 'Stable Release %s (Windows 64 bit)' % tag.lstrip('v'), 'draft': draft,
        'prerelease': prerelease, 'published_at': date,
        'assets': [{'name': 'VinaText-Setup-x64.exe', 'browser_download_url': 'https://github.com/vinadevs/VinaText/releases/download/%s/VinaText-Setup-x64.exe' % tag}],
        'body': '## Changes\n<script>alert(1)</script>'}).encode()


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def send(self, code, body=b'', headers=(), length=True):
        self.send_response(code)
        self.send_header('Content-Type', 'application/json; charset=utf-8')
        for k, v in headers:
            self.send_header(k, v)
        if length:
            self.send_header('Content-Length', str(len(body)))
        else:
            self.send_header('Connection', 'close')
            self.close_connection = True
        self.end_headers()
        try:
            self.wfile.write(body)
        except OSError:
            pass

    def do_GET(self):
        srv = self.server.owner
        n = int(self.headers.get('Content-Length') or 0)
        srv.requests.append({'method': 'GET', 'path': self.path, 'headers': {k.lower(): v for k, v in self.headers.items()},
                             'body': self.rfile.read(n) if n else b'', 'time': time.time()})
        p = self.path
        if p.endswith('/releases/latest') or p == '/latest':
            return self.latest(srv.latest)
        cases = {
            '/latest-newer': lambda: self.send(200, release('v9.9')),
            '/latest-same': lambda: self.send(200, release('v2.2')),
            '/notfound': lambda: self.send(404, b'{"message":"Not Found"}'),
            '/redirect': lambda: self.send(302, b'', [('Location', 'https://evil.example/latest')]),
            '/rate429': lambda: self.send(429, b'{"message":"rate"}', [('Retry-After', '120')]),
            '/rate403': lambda: self.send(403, b'{"message":"API rate limit exceeded"}', [('X-RateLimit-Remaining', '0'), ('X-RateLimit-Reset', str(1800000000 + 300))]),
            '/forbidden': lambda: self.send(403, b'{"message":"Forbidden"}'),
            '/unavailable': lambda: self.send(503, b'<html>unavailable</html>'),
            '/huge-declared': lambda: self.send(200, b' ' * (2 << 20)),
            '/huge-undeclared': lambda: self.send(200, b' ' * (2 << 20), length=False),
            '/deep': lambda: self.send(200, b'[' * 450000 + b']' * 450000),
            '/badurl': lambda: self.send(200, release('v9.9', url='https://evil.example/vinadevs/VinaText/releases/tag/v9.9')),
        }
        if p in cases:
            return cases[p]()
        if p == '/understated':
            # Content-Length says 100, 2 MB follow
            self.send_response(200); self.send_header('Content-Length', '100'); self.end_headers()
            try: self.wfile.write(b'x' * (2 << 20))
            except OSError: pass
            return
        if p == '/truncated':
            body = release('v9.9')
            self.send_response(200); self.send_header('Content-Length', str(len(body))); self.end_headers()
            self.wfile.write(body[:len(body) // 2]); self.wfile.flush()
            self.close_connection = True
            self.connection.shutdown(socket.SHUT_RDWR)
            return
        if p == '/hang':
            return self.hang(30)
        if p == '/drip':
            self.send_response(200); self.send_header('Content-Length', '100'); self.end_headers()
            for _ in range(30):
                if srv.stopping.is_set(): return
                try: self.wfile.write(b' '); self.wfile.flush()
                except OSError: return
                time.sleep(1)
            return
        self.send(404, b'{}')

    def hang(self, seconds):
        end = time.time() + seconds
        while time.time() < end and not self.server.owner.stopping.is_set():
            time.sleep(.1)
        self.close_connection = True

    def latest(self, spec):
        """spec: tag, delay (seconds before the answer), mode: ok | hang | 404 | 503 | 429 | json | draft | prerelease | badurl"""
        time.sleep(spec.get('delay', 0))
        mode = spec.get('mode', 'ok')
        if mode == 'hang': return self.hang(60)
        if mode == '404': return self.send(404, b'{"message":"Not Found"}')
        if mode == '503': return self.send(503, b'{}')
        if mode == '429': return self.send(429, b'{}', [('Retry-After', str(spec.get('retry', 3600)))])
        if mode == 'json': return self.send(200, b'{"tag_name": ')
        tag = spec.get('tag', 'v9.9')
        url = 'https://evil.example/x/releases/tag/' + tag if mode == 'badurl' else spec.get('url')
        self.send(200, release(tag, url=url, draft=mode == 'draft', prerelease=mode == 'prerelease', name=spec.get('name')))


class Server:
    def __init__(self):
        self.requests = []
        self.latest = {'tag': 'v9.9'}
        self.stopping = threading.Event()
        self.httpd = ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.httpd.daemon_threads = True
        self.httpd.owner = self
        self.port = self.httpd.server_address[1]
        self.url = 'http://127.0.0.1:%d/repos/vinadevs/VinaText/releases/latest' % self.port
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)

    def latest_requests(self):
        return [r for r in self.requests if r['path'].endswith('/releases/latest')]

    def stop(self):
        self.stopping.set()
        self.httpd.shutdown()
        self.httpd.server_close()


def start():
    s = Server()
    s.thread.start()
    return s
