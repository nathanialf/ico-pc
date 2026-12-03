# PACE3: the pace_loop cells FIX-BACKOFF set (fixbackoff/step_rule_cells.py,
# backoff_cells.py, rc9_test_cells.py) re-run with the rule by the frame's
# shape (SHAPE True: each step planned by its kind's typical time, the step
# after the next only behind a new frame's picture), uniform steps as before.
# Run: python3 -I rebase_cells.py
import sys, runpy
sys.path.insert(0, '.')
import pr_sim
pr_sim.SHAPE = True
for cell in ('step_rule_cells', 'backoff_cells', 'rc9_test_cells'):
    print('=====', cell)
    runpy.run_path(f'../fixbackoff/{cell}.py', run_name='__main__')
