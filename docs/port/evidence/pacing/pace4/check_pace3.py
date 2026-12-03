# PACE4: with EST 'max' and STEP_SHARE 'one' this model is PACE3's exactly
# (its rebase_cells.out and rc10_cells.out byte for byte).  Run: python3 -I check_pace3.py
import sys, io, contextlib, runpy, os
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
os.chdir(here)
import pr_sim
pr_sim.EST = 'max'; pr_sim.STEP_SHARE = 'one'; pr_sim.SHAPE = True
buf = io.StringIO()
with contextlib.redirect_stdout(buf):
    for cell in ('step_rule_cells', 'backoff_cells', 'rc9_test_cells'):
        print('=====', cell)
        runpy.run_path(f'../fixbackoff/{cell}.py', run_name='__main__')
print('rebase_cells', 'identical' if buf.getvalue() == open('../pace3/rebase_cells.out').read() else 'DIFFERENT')
buf = io.StringIO()
with contextlib.redirect_stdout(buf):
    runpy.run_path('../pace3/rc10_cells.py', run_name='__main__')
print('rc10_cells', 'identical' if buf.getvalue() == open('../pace3/rc10_cells.out').read() else 'DIFFERENT')
