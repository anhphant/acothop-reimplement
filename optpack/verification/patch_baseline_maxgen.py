from pathlib import Path
import shutil

root = Path(__file__).resolve().parent
src = root / "baseline_src"
dst = root / "baseline_src_maxgen"
if dst.exists():
    shutil.rmtree(dst)
shutil.copytree(src, dst)

main = dst / "src" / "esaco" / "main.cpp"
s = main.read_text(encoding="utf-8-sig")
needle = '        else if (a == "--ptries")                                p.ptries = stoi(v);\n'
assert needle in s, "ptries CLI anchor missing"
s = s.replace(needle, needle + '        else if (a == "--max-generations")                       p.max_generations = stoi(v);\n', 1)
needle = "    while(!termination_criterion()) {\n"
assert needle in s, "loop anchor missing"
s = s.replace(needle, """    while(!termination_criterion() &&
          (p.max_generations == 0 || iteration <= p.max_generations)) {
""", 1)
main.write_text(s, encoding="utf-8")

param = dst / "src" / "esaco" / "problem" / "thopproblem.cpp"
t = param.read_text(encoding="utf-8-sig")
needle = "    int ptries = 1;\n"
assert needle in t
t = t.replace(needle, needle + "    int max_generations = 0; // testing-only generation cap\n", 1)
param.write_text(t, encoding="utf-8")
print("patched testing-only copy:", dst)
