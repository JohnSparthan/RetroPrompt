"""Presentation of paired Markdown emphasis, keeping the stored message intact."""
import re

TOKEN = re.compile(r'(`+|\*{2,})')
FENCE = re.compile(r'^ {0,3}(`{3,}|~{3,})')

def quoted(text):
    if '**' not in text:
        return text
    lines = []
    fence = ''
    inline = ''
    for line in text.splitlines(keepends=True):
        marker = FENCE.match(line)
        if fence:
            if marker and marker[1].startswith(fence) and not line[marker.end():].strip():
                fence = ''
        elif marker:
            fence = marker[1]
            inline = ''
        else:
            pieces = TOKEN.split(line)
            opening = None
            for i in range(1,len(pieces),2):
                token = pieces[i]
                if token.startswith('`'):
                    if inline == token:
                        inline = ''
                    elif not inline and token in pieces[i+1:]:
                        inline = token
                elif not inline and token == '**' and not pieces[i-1].endswith('\\'):
                    if opening is not None and pieces[i-1] and not pieces[i-1][-1].isspace():
                        pieces[opening] = pieces[i] = '"'
                        opening = None
                    elif pieces[i+1] and not pieces[i+1][0].isspace():
                        opening = i
            line = ''.join(pieces)
        lines.append(line)
    return ''.join(lines)
