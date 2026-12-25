"""Run the deployed Xtensa kernels' numeric checks in an isolated, non-flashing QEMU image."""
from pathlib import Path
import sys,shutil
import os,tempfile,subprocess
from qemu_app import run
src=Path(__file__).resolve().parents[1]
def prepare(dst):
    for filename in ("CMakeLists.txt","sdkconfig.defaults"):
        shutil.copyfile(src/filename,dst/filename)
    for directory in ("main","components"):
        shutil.copytree(src/directory,dst/directory,ignore=shutil.ignore_patterns("build","__pycache__","*.pyc"))
    def wr(p,s): p.write_bytes(s.encode())
    core=Path('components/ltvox_mini/src/core/vocoder.c')
    white=(src/'tests/board/renderer_test.c').read_text('utf8')
    white=white[white.index('#define REQUIRE'):white.index('int main(void)')]
    white=white.replace('exit(2);','abort();').replace('int16_t q[40];','_Alignas(16) int16_t q[40];')
    wr(dst/core,(src/core).read_text('utf8')+'\n#include <stdio.h>\n#include <stdlib.h>\nvoid lt_s3_selftest(void);\n'+white+'\n'+(src/'tests/board/xtensa_math.inc').read_text('utf8')+'\n')
    m=Path('main/main.c')
    wr(dst/m,(src/m).read_text('utf8').replace('    const int64_t start = esp_timer_get_time();','    extern void lt_s3_selftest(void);\n    lt_s3_selftest();\n    const int64_t start = esp_timer_get_time();'))
    wr(dst/'sdkconfig.defaults',(src/'sdkconfig.defaults').read_text('utf8')+'\nCONFIG_ESP_MAIN_TASK_STACK_SIZE=24576\nCONFIG_ESP_TASK_WDT_TIMEOUT_S=20\n')
if __name__=='__main__':
    tool=Path(os.environ['IDF_PATH'])/'tools/idf.py'
    with tempfile.TemporaryDirectory(prefix='lt_s3_math_') as work:
        dst=Path(work)
        prepare(dst)
        subprocess.run([sys.executable,str(tool),'build'],cwd=dst,check=True)
        run(dst/'build','S3 NUMERIC PASS')

