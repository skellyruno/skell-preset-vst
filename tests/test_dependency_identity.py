import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

class SourceIdentity(unittest.TestCase):
    def test_line_endings_and_corruption(self):
        cmake=shutil.which('cmake')
        self.assertIsNotNone(cmake, 'CMake is required for source-provenance regression')
        helper=Path(__file__).resolve().parents[1]/'cmake/VerifySourceIdentity.cmake'
        canonical='// UTF-8: rôle — native room\nfloat room = 0.5f;\n'.encode('utf-8')
        expected=hashlib.sha256(canonical).hexdigest()
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder); source=root/'source.h'; script=root/'verify.cmake'
            script.write_text(f'include("{helper.as_posix()}")\nskell_verify_source_identity("{source.as_posix()}" "{expected}" "Fixture")\n',encoding='utf-8')
            cases=[('LF',canonical,True),('CRLF',canonical.replace(b'\n',b'\r\n'),True),
                   ('DSP changed',canonical.replace(b'0.5f',b'0.6f'),False),
                   ('Encoding changed',canonical.decode('cp1252').encode('utf-8'),False)]
            for name,data,valid in cases:
                with self.subTest(name=name):
                    source.write_bytes(data)
                    result=subprocess.run([cmake,'-P',str(script)],capture_output=True,text=True)
                    self.assertEqual(result.returncode==0,valid,result.stdout+result.stderr)
                    if not valid:self.assertIn('Actual LF SHA256:',result.stderr)

if __name__=='__main__':unittest.main()
