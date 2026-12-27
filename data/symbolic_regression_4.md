The target function is:

$$$
f(x,y,z,w,a,b,u,v) = (x-y)(z-w)(a-b)
$$$

Dataset characteristics:

- number of samples: 200;
- sampling method: Python's `random.Random(42)`, with eight independent uniform
  draws per row in column order;
- input range: $[-3,3]$ for each variable;
- column order: `target`, `x`, `y`, `z`, `w`, `a`, `b`, `u`, `v`;
- noise: none;
- numerical precision: 17 significant digits (double precision).

The task tests feature selection and the discovery of three-way interactions.
Even the product of any two of the three differences has zero population
correlation with the target. The variables $u$ and $v$ are irrelevant.
