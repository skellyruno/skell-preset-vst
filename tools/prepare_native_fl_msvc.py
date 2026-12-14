"""Apply narrow, reproducible MSVC portability fixes to pinned build copies.

The upstream checkout is unchanged. Arithmetic and DSP statement order are
preserved; GNU's force-inline annotation gets its MSVC equivalent and local
names are made unambiguous. Preserve the upstream AGPL license/notices.
"""
from pathlib import Path
import re
import sys

source, destination = map(Path, sys.argv[1:3])
msvc = '--msvc' in sys.argv[3:]
destination.mkdir(parents=True, exist_ok=True)

def write(name, text):
    target = destination / name
    if not target.exists() or target.read_text(encoding='utf-8') != text:
        target.write_text(text, encoding='utf-8', newline='\n')

def rename_scope(text, signature, names):
    start = text.index(signature)
    opening = text.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        if text[end] == '{': depth += 1
        elif text[end] == '}': depth -= 1
        end += 1
    region = text[start:end]
    for old, new in names.items():
        if re.search(r'(?:\.|->)\s*' + old + r'\b', region):
            raise ValueError('Qualified identifier needs manual review: ' + signature)
        region = re.sub(r'\b' + old + r'\b', new, region)
    return text[:start] + region + text[end:]

# Keep only the Reeverb 2 engine namespace. DAW factories and Reeverb 1
# reference the DAW's slot factory, which is outside this engine-only library.
room = (source / 'Reeverb2.cpp').read_text(encoding='utf-8')
marker = '} // namespace reeverb2'
assert room.count(marker) == 1, 'Pinned Reeverb namespace boundary changed'
formatter_signature = 'std::string reeverb2ParamText (int param, float value01)'
assert room.count(formatter_signature) == 1, 'Pinned Reeverb formatter changed'
formatter = room[room.index(formatter_signature):room.rindex('} // namespace lynx')]
room = room[:room.index(marker) + len(marker)] + '\n' + formatter + '\n} // namespace lynx\n'
if msvc:
    room = rename_scope(room, 'void update()', {'d': 'diffusionValue'})
    room = rename_scope(room, 'void reverb (const float* x, float* wetOut, float* erOut, int n)',
                        {'erBuf': 'reflectionRing'})
write('Reeverb2.cpp', room)
if not msvc:
    for name in ['HarmlessFx.cpp', 'FruityDynamics.cpp', 'CpuFeatures.h']:
        write(name, (source / name).read_text(encoding='utf-8'))
    sys.exit(0)

text = (source / 'HarmlessFx.cpp').read_text(encoding='utf-8')
annotation = '__attribute__ ((always_inline)) inline'
assert text.count(annotation) == 1, 'Pinned force-inline site changed'
text = text.replace(annotation, '__forceinline')
text = rename_scope(text, 'void processBand (int b, float* xl, float* xr, int n)',
                    {'xl': 'bandLeft', 'xr': 'bandRight'})
# The Harmor distortion branches shadow the owning class's pimpl member.
for serial in range(20):
    position = text.find('const auto d =', text.index('float dr = 0.0f, wt = 0.0f;'))
    if position < 0 or position > text.index('float dr = 0.0f, wt = 0.0f;') + 5000:
        break
    opening = text.rfind('{', 0, position)
    depth, end = 1, opening + 1
    while depth:
        if text[end] == '{': depth += 1
        elif text[end] == '}': depth -= 1
        end += 1
    region = text[opening:end]
    assert not re.search(r'(?:\.|->)\s*d\b', region)
    text = text[:opening] + re.sub(r'\bd\b', 'shapeValue' + str(serial), region) + text[end:]
write('HarmlessFx.cpp', text)

text = (source / 'FruityDynamics.cpp').read_text(encoding='utf-8')
text = rename_scope(text, 'float compressorGain (float level) const', {'level': 'detectorLevel'})
write('FruityDynamics.cpp', text)

text = (source / 'CpuFeatures.h').read_text(encoding='utf-8')
original = 'const char* v = std::getenv ("LYNX_CPU");'
assert text.count(original) == 1, 'Pinned environment query changed'
text = text.replace(original, 'char environment[16] {};\n    std::size_t required = 0;\n'
    '    (void) getenv_s (&required, environment, sizeof (environment), "LYNX_CPU");\n'
    '    const char* v = environment;')
write('CpuFeatures.h', text)
