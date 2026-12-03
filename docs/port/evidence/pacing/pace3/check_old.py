# PACE3: with SHAPE False the model is FIX-BACKOFF's exactly (its cells' outputs)
import sys, io, contextlib, runpy
sys.path.insert(0, '.')
import pr_sim
pr_sim.SHAPE = False
for cell in ('step_rule_cells', 'backoff_cells', 'rc9_test_cells'):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        runpy.run_path(f'../fixbackoff/{cell}.py', run_name='__main__')
    ref = open(f'../fixbackoff/{cell}.out').read()
    print(cell, 'identical' if buf.getvalue() == ref else 'DIFFERENT')
