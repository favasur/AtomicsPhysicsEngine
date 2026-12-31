"""Writes uimatter.inc, the look of the menus (native/engine/shaders/uimatter.glsl) as a C++ string for the start menu's shader.
Usage: python uimatter.py <output folder>"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))


def write(folder):
    with open(os.path.join(HERE, '..', 'native', 'engine', 'shaders', 'uimatter.glsl'), encoding='utf-8') as f: text = f.read()
    text, to = 'R"GLSL(\n' + text + ')GLSL"\n', os.path.join(folder, 'uimatter.inc')
    try:
        with open(to, encoding='utf-8') as f:
            if f.read() == text: return  # so that nothing is compiled for nothing
    except OSError: pass
    with open(to, 'w', encoding='utf-8', newline='\n') as f: f.write(text)


if __name__ == '__main__': write(sys.argv[1])
