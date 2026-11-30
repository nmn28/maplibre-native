#!/usr/bin/env python3
"""Check that every static_assert(sizeof(X) == N) in the C++ *_ubo.hpp headers
matches the corresponding Metal mtl/*.hpp struct exactly.

Parses lines like:
  static_assert(sizeof(FooUBO) == 5 * 16);       // C++ (may omit trailing message)
  static_assert(sizeof(FooUBO) == 5 * 16, ".."); // Metal
and evaluates the size expression numerically (supports +, *, integer literals).
"""

import re, sys, pathlib, ast

ROOT = pathlib.Path(__file__).resolve().parents[2]
CPP_DIR = ROOT / "include" / "mln" / "shaders"
MTL_DIR = CPP_DIR / "mtl"

def eval_size_expr(expr_str):
    """Evaluate a C-style integer expression (supports +, *, (), digits, identifiers skipped)."""
    # Strip trailing comma, quotes, closing parens from static_assert
    s = expr_str.strip().rstrip(',').rstrip('"').strip()
    # Only keep digits, spaces, *, +, (, )
    cleaned = re.sub(r'[^\d\s*+()]', '', s)
    if not cleaned.strip():
        return None
    try:
        return int(eval(cleaned, {"__builtins__": {}}))
    except:
        return None

def parse_sizes(directory, glob_pattern):
    """Return {struct_name: evaluated_size} from all matching files."""
    sizes = {}
    for path in sorted(directory.glob(glob_pattern)):
        text = path.read_text()
        # Find all static_assert(sizeof(X) == EXPR ...) patterns
        for m in re.finditer(r'static_assert\s*\(\s*sizeof\s*\(\s*(\w+)\s*\)\s*==\s*(.+?)(?:,\s*"[^"]*")?\s*\)', text):
            name = m.group(1)
            val = eval_size_expr(m.group(2))
            if val is not None:
                sizes[name] = (val, str(path.relative_to(ROOT)))
    return sizes

cpp_sizes = parse_sizes(CPP_DIR, "*_ubo.hpp")
mtl_sizes = parse_sizes(MTL_DIR, "*.hpp")

mismatches = 0
checked = 0
for name in sorted(set(cpp_sizes) & set(mtl_sizes)):
    cpp_val, cpp_file = cpp_sizes[name]
    mtl_val, mtl_file = mtl_sizes[name]
    checked += 1
    if cpp_val != mtl_val:
        mismatches += 1
        print(f"MISMATCH  {name}: C++ {cpp_val} ({cpp_file}) vs Metal {mtl_val} ({mtl_file})")
    else:
        print(f"OK        {name}: {cpp_val} bytes")

print(f"\nChecked {checked} structs, {mismatches} mismatches")
if mismatches:
    sys.exit(1)
