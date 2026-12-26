"""editor_commands_test.py: the text commands of the Document menu, each run on a known text, the result compared byte for byte.

Covered: lines (duplicate, copy up or down, move up or down, transpose, insert above or below, delete), delete word or to line
start or end, line numbering (number, letter, Roman, number at the end; the value is typed in VinaText's own input box),
comments (line, block, toggle; Python, C++ and HTML), the 17 case conversions, reverse, quotes, slashes, sort (4 orders),
remove duplicates (lines, words), remove spaces and empty lines, tabs and spaces, indent and unindent, encode and decode
(Base64, hex, decimal, binary, octal; invalid Base64 is refused and the text kept), the word and line counts (read in
VinaText's log), selection commands (expand, to quote, to line, word and part, paragraph, file start and end, invert) and the
multiple-selection commands (add line above or below, cursors at line ends, split into lines, next, previous and all
occurrences, swap two selections). Each edit is one undo step: Undo brings the text back, then Redo brings the result back.
Undo All and Redo All walk the whole history.
Window messages only: the text is set and read with Scintilla messages, the commands are WM_COMMAND, the clipboard is not used.
"""
import ctypes as C
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vt  # noqa: E402
from vt import R, cls, kids, send, wait  # noqa: E402

SETSEL, GETSELECTIONS, GETCURRENTPOS, GETANCHOR = 2160, 2570, 2008, 2009
UNDO, REDO, CANUNDO, EMPTYUNDO, SETMULTI, ADDSEL = 2176, 2011, 2174, 2175, 2563, 2573
GETSELN_START, GETSELN_END = 2585, 2587
WM_SETTEXT = 0x0C

S = b"hello World foo_bar\nzeta Alpha alpha\n\n  beta   gamma  \nhello World foo_bar\nPascalCaseWord snake_case_word\n"
CARET, LINE2, ALL = (4, 4), (20, 37), (0, len(S))


def rep(line2):
    """S with its second line replaced"""
    return S.replace(b'zeta Alpha alpha', line2, 1)


# (name, command, file, text, selection, expected text)
TEXT = [
    ('duplicate the line', 'ID_EDIT_DUPLICATE_SELECTION', 'txt', S, CARET, b'hello World foo_bar\n' + S),
    ('duplicate the selection', 'ID_EDIT_DUPLICATE_SELECTION', 'txt', S, LINE2, rep(b'zeta Alpha alpha\nzeta Alpha alpha')),
    ('copy line up', 'ID_SELECTION_COPY_LINE_UP', 'txt', S, CARET, b'hello World foo_bar\n' + S),
    ('copy line down', 'ID_SELECTION_COPY_LINE_DOWN', 'txt', S, LINE2, rep(b'zeta Alpha alpha\nzeta Alpha alpha')),
    ('copy all lines down', 'ID_SELECTION_COPY_LINE_DOWN', 'txt', S, ALL, S + S),
    ('move line up', 'ID_EDIT_MOVE_SELECTED_LINE_UP', 'txt', S, LINE2,
     b'zeta Alpha alpha\nhello World foo_bar\n' + S.split(b'\n', 2)[2]),
    ('move the first line up: nothing', 'ID_EDIT_MOVE_SELECTED_LINE_UP', 'txt', S, CARET, S),
    ('move line down', 'ID_EDIT_MOVE_SELECTED_LINE_DOWN', 'txt', S, CARET,
     b'zeta Alpha alpha\nhello World foo_bar\n' + S.split(b'\n', 2)[2]),
    ('transpose with the line above', 'ID_LINE_TRANSPOSE', 'txt', S, (21, 21),
     b'zeta Alpha alpha\nhello World foo_bar\n' + S.split(b'\n', 2)[2]),
    ('insert line above', 'ID_EDIT_INSERT_LINE_ABOVE', 'txt', S, CARET, b'\n' + S),
    ('insert line below', 'ID_EDIT_INSERT_LINE_BELOW', 'txt', S, CARET, S.replace(b'\n', b'\n\n', 1)),
    ('delete line', 'ID_EDIT_DELETE_LINE', 'txt', S, CARET, S.split(b'\n', 1)[1]),
    ('delete word left', 'ID_DELETE_LEFT_WORD', 'txt', S, CARET, S[4:]),
    ('delete word right', 'ID_DELETE_RIGHT_WORD', 'txt', S, CARET, b'hell' + S[6:]),
    ('delete to line start', 'ID_DELETE_TO_BEGIN_LINE', 'txt', S, CARET, S[4:]),
    ('delete to line end', 'ID_DELETE_TO_END_LINE', 'txt', S, CARET, b'hell' + S[19:]),
    # case
    ('UPPER CASE (word at caret)', 'ID_DOCUMENT_TO_UPPER_CASE', 'txt', S, CARET, b'HELLO' + S[5:]),
    ('UPPER CASE (selection)', 'ID_DOCUMENT_TO_UPPER_CASE', 'txt', S, LINE2, rep(b'ZETA ALPHA ALPHA')),
    ('lower case', 'ID_DOCUMENT_TO_LOWER_CASE', 'txt', S, ALL, S.lower()),
    ('Title Case', 'ID_DOCUMENT_TO_TIILE_UPPER', 'txt', S, LINE2, rep(b'Zeta Alpha Alpha')),
    ('Sentence case', 'ID_DOCUMENT_TO_SENTENCE_CASE', 'txt', S, LINE2, rep(b'Zeta alpha alpha')),
    ('iNVERT cASE', 'ID_DOCUMENT_TO_INVERT_CASE', 'txt', S, ALL, S.swapcase()),
    ('camelCase', 'ID_DOCUMENT_TO_UPPER_CASE_CAMEL', 'txt', S, ALL,
     b'helloWorldFooBar\nzetaAlphaAlpha\n\n  betaGamma  \nhelloWorldFooBar\npascalCaseWordSnakeCaseWord\n'),
    ('PascalCase', 'ID_DOCUMENT_TO_PASCAL_CASE', 'txt', S, ALL,
     b'HelloWorldFooBar\nZetaAlphaAlpha\n\n  BetaGamma  \nHelloWorldFooBar\nPascalCaseWordSnakeCaseWord\n'),
    ('dot.case', 'ID_DOCUMENT_TO_DOT_CASE', 'txt', S, ALL,
     b'hello.world.foo.bar\nzeta.alpha.alpha\n\n  beta.gamma  \nhello.world.foo.bar\npascal.case.word.snake.case.word\n'),
    ('snake_case', 'ID_DOCUMENT_TO_LOWER_CASE_SNAKE', 'txt', S, ALL,
     b'hello_world_foo_bar\nzeta_alpha_alpha\n\n  beta_gamma  \nhello_world_foo_bar\npascal_case_word_snake_case_word\n'),
    ('UPPER_SNAKE', 'ID_DOCUMENT_TO_UPPER_CASE_SNAKE', 'txt', S, LINE2, rep(b'ZETA_ALPHA_ALPHA')),
    ('Pascal_Snake', 'ID_DOCUMENT_TO_PASCAL_SNAKE_CASE', 'txt', S, LINE2, rep(b'Zeta_Alpha_Alpha')),
    ('kebab-case', 'ID_DOCUMENT_TO_LOWER_KEBAB_CASE', 'txt', S, LINE2, rep(b'zeta-alpha-alpha')),
    ('UPPER-KEBAB', 'ID_DOCUMENT_TO_UPPER_KEBAB_CASE', 'txt', S, LINE2, rep(b'ZETA-ALPHA-ALPHA')),
    ('Pascal-Kebab', 'ID_DOCUMENT_TO_PASCAL_KEBAB_CASE', 'txt', S, LINE2, rep(b'Zeta-Alpha-Alpha')),
    ('PascalCase to split words', 'ID_DOCUMENT_PASCAL_CASE_TO_SPLIT_CASE', 'txt', S, ALL,
     S.replace(b'PascalCaseWord', b'Pascal Case Word')),
    ('snake_case to split words', 'ID_DOCUMENT_SNAKE_CASE_TO_SPLIT_CASE', 'txt', S, ALL,
     S.replace(b'foo_bar', b'foo bar').replace(b'snake_case_word', b'snake case word')),
    ('upper case keeps Vietnamese letters', 'ID_DOCUMENT_TO_UPPER_CASE', 'txt', 'xin chào việt nam\n'.encode(), (0, 22),
     'XIN CHÀO VIỆT NAM\n'.encode()),
    # convert
    ('reverse the word', 'ID_DOCUMENT_TO_REVERSE_TEXT', 'txt', S, CARET, b'olleh' + S[5:]),
    ('reverse the selection', 'ID_DOCUMENT_TO_REVERSE_TEXT', 'txt', S, LINE2, S[:20] + b'\nahpla ahplA atez' + S[37:]),
    ('quote the word', 'ID_EDIT_SELECTION_TO_DOUBLE_QUOTE', 'txt', S, CARET, b'"hello"' + S[5:]),
    ('backslash to slash', 'ID_EDIT_CONVERT_BACKSLASH_TO_FOWARDSLASH', 'txt', b'C:\\dir\\file.txt and a/b\n', None,
     b'C:/dir/file.txt and a/b\n'),
    ('backslash to slash (selection only)', 'ID_EDIT_CONVERT_BACKSLASH_TO_FOWARDSLASH', 'txt', b'C:\\dir\\file.txt\nx\\y\n',
     (0, 16), b'C:/dir/file.txt\nx\\y\n'),
    ('slash to backslash', 'ID_EDIT_CONVERT_FOWARDSLASH_TO_BACKSLASH', 'txt', b'C:\\dir\\file.txt and a/b\n', None,
     b'C:\\dir\\file.txt and a\\b\n'),
    ('backslash to double backslash', 'ID_EDIT_CONVERT_BACKSLASH_TO_DOUBLESLASH', 'txt', b'C:\\dir\\f and a/b\n', None,
     b'C:\\\\dir\\\\f and a/b\n'),
    # sort and remove
    ('sort A to Z', 'ID_EDIT_SORT_LINE_AZ', 'txt', S, None,
     b'\n  beta   gamma  \nhello World foo_bar\nhello World foo_bar\nPascalCaseWord snake_case_word\nzeta Alpha alpha\n'),
    ('sort A to Z ignores case', 'ID_EDIT_SORT_LINE_AZ', 'txt', b'b\nB\na\nA\nc', None, b'a\nA\nb\nB\nc'),
    ('sort Z to A', 'ID_EDIT_SORT_LINE_ZA', 'txt', S, None,
     b'zeta Alpha alpha\nPascalCaseWord snake_case_word\nhello World foo_bar\nhello World foo_bar\n  beta   gamma  \n\n'),
    ('sort by length, shortest first', 'ID_EDIT_SORT_LINE_ASCENDING', 'txt', S, None,
     b'\nzeta Alpha alpha\n  beta   gamma  \nhello World foo_bar\nhello World foo_bar\nPascalCaseWord snake_case_word\n'),
    ('sort by length, longest first', 'ID_EDIT_SORT_LINE_DECENDING', 'txt', S, None,
     b'PascalCaseWord snake_case_word\nhello World foo_bar\nhello World foo_bar\nzeta Alpha alpha\n  beta   gamma  \n\n'),
    ('remove duplicate lines, keep one', 'ID_EDIT_REMOVE_DUPLICATE_LINE', 'txt', S, None,
     b'hello World foo_bar\nzeta Alpha alpha\n\n  beta   gamma  \nPascalCaseWord snake_case_word\n'),
    ('remove duplicate lines, keep none', 'ID_EDIT_REMOVE_DUPLICATE_LINE_NOT_KEEP', 'txt', S, None,
     b'zeta Alpha alpha\n\n  beta   gamma  \nPascalCaseWord snake_case_word\n'),
    ('remove duplicate words in each line', 'ID_EDIT_REMOVE_DUPLICATE_WORD_IN_LINE', 'txt',
     b'one two one three two\nfour four Four\n', None, b'one two three\nfour Four\n'),
    ('remove duplicate words, match case', 'ID_EDIT_REMOVE_DUPLICATE_MACTCH_CASE_WORD', 'txt', S, None,
     b'hello World foo_bar\nzeta Alpha alpha\n\n  beta   gamma  \n\nPascalCaseWord snake_case_word\n'),
    ('remove duplicate words, any case', 'ID_EDIT_REMOVE_DUPLICATE_WORD', 'txt', S, None,
     b'hello World foo_bar\nzeta Alpha\n\n  beta   gamma  \n\nPascalCaseWord snake_case_word\n'),
    ('remove spaces', 'ID_EDIT_REMOVE_SPACE', 'txt', S, None,
     b'helloWorldfoo_bar\nzetaAlphaalpha\n\nbetagamma\nhelloWorldfoo_bar\nPascalCaseWordsnake_case_word\n'),
    ('remove spaces (selection only)', 'ID_EDIT_REMOVE_SPACE', 'txt', S, LINE2, rep(b'zetaAlphaalpha')),
    ('remove empty lines', 'ID_EDIT_REMOVE_EMPTY_LINE', 'txt', S, None, S.replace(b'\n\n', b'\n')),
    # whitespace and indentation
    ('4 spaces to tab', 'ID_OPTIONS_REPLACE_SPACE_BY_TAB', 'txt', b'    one\n        two\n  three\n', None,
     b'\tone\n\t\ttwo\n  three\n'),
    ('tab to 4 spaces', 'ID_OPTIONS_REPLACE_TAB_BY_SPACE', 'txt', b'\tone\n\t\ttwo\na\tb\n', None,
     b'    one\n        two\na    b\n'),
    ('indent the selected lines (a tab in a text file)', 'ID_INCREASE_TAB_INDENTATION', 'txt', S, ALL,
     b'\n'.join((b'\t' + l if l else l) for l in S.split(b'\n'))),
    ('indent the selected lines (4 spaces in Python)', 'ID_INCREASE_TAB_INDENTATION', 'py', S, ALL,
     b'\n'.join((b'    ' + l if l else l) for l in S.split(b'\n'))),
    ('unindent the selected lines', 'ID_DECREASE_TAB_INDENTATION', 'txt', S, ALL, S.replace(b'  beta', b'beta')),
    # encode and decode
    ('to Base64', 'ID_TOOL_TO_BASE64', 'txt', S, LINE2, S[:20] + b'emV0YSBBbHBoYSBhbHBoYQo=' + S[37:]),
    ('from Base64', 'ID_TOOL_FROM_BASE64', 'txt', b'aGVsbG8gd29ybGQ=', None, b'hello world'),
    ('invalid Base64 keeps the text', 'ID_TOOL_FROM_BASE64', 'txt', b'not base64 !!', None, b'not base64 !!'),
    ('to hex', 'ID_TOOLS_CONVERT_TEXT_TO_HEXA', 'txt', b'hello\n', None, b'68656C6C6F0A'),
    ('from hex', 'ID_TOOLS_CONVERT_TEXT_FROM_HEXA', 'txt', b'68656C6C6F', None, b'hello'),
    ('to decimal', 'ID_TOOLS_CONVERT_TEXT_TO_DECIMAL', 'txt', b'hi', None, b'104 105'),
    ('from decimal', 'ID_TOOLS_CONVERT_TEXT_FROM_DECIMAL', 'txt', b'104 101 108 108 111', None, b'hello'),
    ('to binary', 'ID_TOOLS_CONVERT_TEXT_TO_BINARY', 'txt', b'hi', None, b'01101000 01101001'),
    ('from binary', 'ID_TOOLS_CONVERT_TEXT_FROM_BINARY', 'txt', b'01101000 01101001', None, b'hi'),
    ('to octal', 'ID_TOOLS_CONVERT_TEXT_TO_OCTA', 'txt', b'hi', None, b'150 151'),
    ('from octal', 'ID_TOOLS_CONVERT_TEXT_FROM_OCTA', 'txt', b'150 151', None, b'hi'),
    # comments
    ('Python: comment the selected lines', 'ID_EDITOR_COMMENT', 'py', S, ALL,
     b'# hello World foo_bar\n# zeta Alpha alpha\n\n  # beta   gamma  \n# hello World foo_bar\n# PascalCaseWord snake_case_word\n'),
    ('Python: uncomment', 'ID_EDITOR_UNCOMMENT', 'py', b'# one\n#two\n    # three\nfour\n', (0, 30),
     b'one\ntwo\n    three\nfour\n'),
    ('Python: toggle comment line by line', 'ID_EDITOR_TOGGLE_COMMENT', 'py', b'# one\ntwo\n', (0, 9), b'one\n# two\n'),
    ('C++: comment', 'ID_EDITOR_COMMENT', 'cpp', b'int a;\nint b;\n', (0, 13), b'// int a;\n// int b;\n'),
    ('C++: toggle removes //', 'ID_EDITOR_TOGGLE_COMMENT', 'cpp', b'// int a;\nint b;\n', (0, 4), b'int a;\nint b;\n'),
    ('C++: block comment', 'ID_EDITOR_BLOCK_COMMENT', 'cpp', b'int a;\nint b;\n', (0, 13), b'/* int a;\nint b; */\n'),
    ('C++: block uncomment', 'ID_EDITOR_BLOCK_UNCOMMENT', 'cpp', b'/* int a; */\n', (0, 12), b'int a;\n'),
    ('HTML: comment', 'ID_EDITOR_COMMENT', 'html', b'<p>x</p>\n', (0, 8), b'<!-- <p>x</p> -->\n'),
]

# (name, command, value typed in the input box, expected)
NUMBERING = [
    ('number the lines from 1', 'ID_EDIT_INDEXING_NUMBER_LINE', '1', b'1 - a\n2 - b\n3 - c\n'),
    ('number the lines from 10', 'ID_EDIT_INDEXING_NUMBER_LINE', '10', b'10 - a\n11 - b\n12 - c\n'),
    ('letter the lines', 'ID_EDIT_INDEXING_ALPHABET_LINE', 'a', b'a - a\nb - b\nc - c\n'),
    ('Roman numbers from 1', 'ID_EDIT_INDEXING_ROMAN_LINE', '1', b'I - a\nII - b\nIII - c\n'),
    ('number at the end of the lines', 'ID_EDIT_END_INDEXING_NUMBER_LINE', '1', b'a - 1\nb - 2\nc - 3\n'),
]

# (name, command, text, selection, expected [anchor, caret] or None, expected number of selections)
SELECTION = [
    ('select the word', 'ID_SELECTION_EXPAND', S, CARET, (0, 5), 1),
    ('select inside quotes', 'ID_SELECTION_TO_QUOTE', b'say "hello world" now\n', (8, 8), (5, 16), 1),
    ('select the line', 'ID_SELECTION_TO_LINE', S, CARET, (0, 19), 1),
    ('extend to word left', 'ID_SELECTION_TO_WORD_LEFT', S, CARET, (4, 0), 1),
    ('extend to word right', 'ID_SELECTION_TO_WORD_RIGHT', S, CARET, (4, 5), 1),
    ('extend to part left', 'ID_SELECTION_TO_PART_LEFT', S, CARET, (4, 0), 1),
    ('extend to part right', 'ID_SELECTION_TO_PART_RIGHT', S, (14, 14), (14, 15), 1),
    ('extend to previous paragraph', 'ID_SELECTION_TO_PREV_PARAGRAPH', S, LINE2, (20, 0), 1),
    ('extend to next paragraph', 'ID_SELECTION_TO_NEXT_PARAGRAPH', S, CARET, (4, 38), 1),
    ('extend to file start', 'ID_SELECTION_TO_BEGIN_FILE', S, LINE2, (0, 37), 1),
    ('extend to file end', 'ID_SELECTION_TO_END_FILE', S, CARET, (4, len(S)), 1),
    ('invert the selection', 'ID_INVERT_SELECTION', S, LINE2, None, 2),
    ('add a cursor on the line above', 'ID_ADD_PREIVOUS_LINE_SELECTION', S, LINE2, None, 2),
    ('add a cursor on the line below', 'ID_ADD_NEXT_LINE_SELECTION', S, CARET, None, 2),
    ('cursors at the ends of the selected lines', 'ID_SELECTION_ADD_CURSORS_TO_LINE_ENDS', S, ALL, None, 6),
    ('split the selection into lines', 'ID_SPLIT_SELECTION_INTO_LINES', S, ALL, None, 7),
    ('add the next occurrence', 'ID_SELECTION_ADD_NEXT_OCCURRENCE', S, (0, 5), None, 2),
    ('add the previous occurrence', 'ID_SELECTION_ADD_PREVIOUS_OCCURRENCE', S, (61, 66), None, 2),
    ('select all occurrences', 'ID_SELECTION_SELECT_ALL_OCCURRENCES', S, (0, 5), None, 2),
    ('select all, whole word and match case', 'ID_EDIT_SELECT_ALL_SELECTION', b'foo Foo foo foobar\n', (0, 3), None, 2),
    ('select all, any case and part of words', 'ID_EDIT_SELECT_ALL_SELECTION_NOT_MC_MW', b'foo Foo foo foobar\n', (0, 3),
     None, 4),
]

# (command, log text, text, expected number)
COUNTS = [
    ('ID_EDIT_COUNT_WORD', 'Words in the file (separated by spaces)', b'one two three\nfour one\n', '4'),
    ('ID_EDIT_COUNT_DUPLICATE_WORD', 'Unique words in the file (separated by spaces)', b'one two three\nfour one\n', '4'),
    ('ID_EDIT_COUNT_DUPLICATE_LINE', 'Duplicate lines in the file', b'a\nb\na\na\n', '2'),
]


def main():
    s = vt.Suite('editor_commands', 'functional')
    with vt.Isolation() as iso:
        files = {e: iso.file('sample.' + e, 'x\n') for e in ('txt', 'py', 'cpp', 'html')}
        log = os.path.join(iso.work, 'logs', 'vinatext.log')
        app = vt.App(list(files.values()))
        wait(lambda: len(app.frames()) >= 4 and app.editor(), 30)
        bufs = []

        def logtext(): return open(log, encoding='utf-8', errors='replace').read() if os.path.exists(log) else ''

        def prepare(ext, text, sel):
            app.activate('sample.' + ext)
            app.set_text(text)
            app.sci(EMPTYUNDO)
            app.sci(SETSEL, *(sel or (0, 0)))

        def run(cmd, answer=None):
            """runs the command; an input box gets the answer typed and OK, any other box is closed; returns the boxes"""
            app.post_cmd(R[cmd])
            seen = []
            end = time.time() + 1.5
            while time.time() < end:
                for h in app.dialogs():
                    if h in seen: continue
                    seen.append(h)
                    edits = [c for c in kids(h) if cls(c) == 'Edit']
                    if answer is not None and edits:
                        b = C.create_unicode_buffer(answer); bufs.append(b)
                        send(edits[0], WM_SETTEXT, 0, C.addressof(b)); send(h, vt.WM_COMMAND, vt.IDOK)
                    else:
                        send(h, vt.WM_COMMAND, vt.IDCANCEL); vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDOK)
                    end = time.time() + .6
                time.sleep(.1)
            return seen

        def sels():
            n = app.sci(GETSELECTIONS)
            return n, (app.sci(GETANCHOR), app.sci(GETCURRENTPOS))

        try:
            # ---- text commands, each followed by Undo and Redo
            for name, cmd, ext, text, sel, want in TEXT:
                prepare(ext, text, sel)
                run(cmd)
                got = app.get_text()
                if not s.check(name, got == want, '' if got == want else (got[:120], want[:120])):
                    continue
                if got != text:
                    app.sci(UNDO); undone = app.get_text()
                    app.sci(REDO); redone = app.get_text()
                    s.check(name + ': one undo step back, redo again', undone == text and redone == want,
                            '' if undone == text else undone[:120])

            prepare('txt', S, ALL)
            run('ID_DOCUMENT_TO_RANDOM_CASE'); got = app.get_text()
            s.check('rAnDoM case changes only the case', got.lower() == S.lower() and got != S, got[:60])

            prepare('cpp', b'/*int a;\nint b;*/\n', (0, 17)); run('ID_EDITOR_BLOCK_UNCOMMENT')
            got = app.get_text()
            s.check('C++: block uncomment with no spaces ("*/" right after punctuation)', got == b'int a;\nint b;\n', got)

            # ---- numbering: the value is typed in VinaText's input box
            for name, cmd, value, want in NUMBERING:
                prepare('txt', b'a\nb\nc\n', (0, 5))
                boxes = run(cmd, value)
                got = app.get_text()
                s.check(name, boxes and got == want, (len(boxes), got))
            prepare('txt', b'a\nb\nc\n', (0, 5))
            run('ID_EDIT_INDEXING_NUMBER_LINE', None)
            s.check('numbering cancelled keeps the text', app.get_text() == b'a\nb\nc\n', app.get_text())

            # ---- selection commands change no text
            for name, cmd, text, sel, want, n in SELECTION:
                prepare('txt', text, sel)
                run(cmd)
                got_n, rng = sels()
                ok = app.get_text() == text and got_n == n and (want is None or rng == want)
                s.check(name, ok, (got_n, rng))
            prepare('txt', b'one two\n', (0, 3)); app.sci(ADDSEL, 4, 7)
            run('ID_EDIT_SWAP_TWO_SELECTIONS')
            s.check('swap two selections', app.get_text() == b'two one\n', app.get_text())

            # ---- counts are written to the log (and the Output panel)
            for cmd, tag, text, want in COUNTS:
                prepare('txt', text, None)
                n = len(logtext())
                run(cmd)
                found = wait(lambda: re.search(re.escape(tag) + r':\s*(\d+)', logtext()[n:]), 5)
                s.check('count: ' + tag, found and found.group(1) == want and app.get_text() == text,
                        found.group(1) if found else 'no log line')

            # ---- Undo All and Redo All
            prepare('txt', b'base\n', None)
            for cmd in ('ID_DOCUMENT_TO_UPPER_CASE', 'ID_EDIT_DUPLICATE_SELECTION', 'ID_EDIT_INSERT_LINE_ABOVE'):
                app.sci(SETSEL, 0, 0); run(cmd)
            final = app.get_text()
            run('ID_EDIT_UNDO_ALL'); first = app.get_text()
            s.check('Undo All goes back to the start', first == b'base\n' and not app.sci(CANUNDO), first)
            run('ID_EDIT_REDO_ALL'); s.check('Redo All comes back to the end', app.get_text() == final, app.get_text())

            s.check('VinaText answers after all the commands', app.responsive())
        finally:
            code = app.close()
        s.check('VinaText closes cleanly', code == 0, code)
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
