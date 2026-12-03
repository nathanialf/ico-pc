# PACE4: the pace_loop cells (FIX-BACKOFF's step_rule_cells, backoff_cells,
# rc9_test_cells; PACE3's rc10_cells) re-run with PACE4's estimates (EST
# 'typ', STEP_SHARE 'half': the window's rule only; the rules before keep
# their recent maximum).  Run: python3 -I rebase_cells.py
import sys, os, runpy
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
os.chdir(here)
import pr_sim
orig_run = pr_sim.run


def run4(*a, **k):
    pr_sim.EST, pr_sim.STEP_SHARE = 'typ', 'half'
    try:
        return orig_run(*a, **k)
    finally:
        pr_sim.EST, pr_sim.STEP_SHARE = 'max', 'one'


pr_sim.run = run4
pr_sim.SHAPE = True
for cell in ('step_rule_cells', 'backoff_cells', 'rc9_test_cells'):
    print('=====', cell)
    runpy.run_path(f'../fixbackoff/{cell}.py', run_name='__main__')
print('===== rc10_cells')
import importlib.util
spec = importlib.util.spec_from_file_location('rc10_cells', '../pace3/rc10_cells.py')
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
m.run = run4
m.pr_sim.run = run4
exec(compile(open('../pace3/rc10_cells.py').read().split("if __name__ == '__main__':")[1].replace('\n    ', '\n'), 'rc10', 'exec'), vars(m))
