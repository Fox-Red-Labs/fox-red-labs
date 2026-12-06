#!/bin/bash
# Flash cost per test and per assertion, measured by adding them (build only).
#   OUT=<scratch> bash host/cost.sh > logs/cost.txt
HERE="$(cd "$(dirname "$0")/.." && pwd)"; OUT=${OUT:?set OUT}; mkdir -p $OUT/cost
flash_of() { OUT=$OUT NAME=$1 SUITE=$2 SUITE_DIR=${3:-$HERE/tests} RUNG=lean GEN_ARGS="$4" bash $HERE/build.sh >$OUT/$1.log 2>&1 && tail -n +2 $OUT/$1/size.txt | head -1 | awk '{print $1+$2}'; }
echo "# slices of suite_assert (lean rung): the first N of its 91 tests, flash bytes of the whole image"
for n in 1 20 40 60 91; do echo "tests=$n flash=$(flash_of cost-slice-$n suite_assert '' "--first 0 --count $n")"; done
# synthetic: N tests with one TEST_ASSERT_EQUAL_INT each; and one test with K assertions
D=$OUT/cost/src; mkdir -p $D
python3 - $D <<'PY'
import sys
d=sys.argv[1]
def w(name, body): open(f"{d}/{name}.c","w").write('#include "unity.h"\nvoid setUp(void){}\nvoid tearDown(void){}\nstatic volatile int v=5;\n'+body)
for n in (1, 10, 20, 40):
    w(f"tests_{n}", "".join(f"void test_case_{i:03d}(void) {{ TEST_ASSERT_EQUAL_INT(v, 5); }}\n" for i in range(n)))
for k in (1, 10, 20, 40):
    w(f"asserts_int_{k}", "void test_one(void) {\n"+"".join("  TEST_ASSERT_EQUAL_INT(v, 5);\n" for _ in range(k))+"}\n")
    w(f"asserts_str_{k}", 'static const char *s = "abc";\nvoid test_one(void) {\n'+"".join('  TEST_ASSERT_EQUAL_STRING(s, "abc");\n' for _ in range(k))+"}\n")
    w(f"asserts_true_{k}", "void test_one(void) {\n"+"".join("  TEST_ASSERT_TRUE(v == 5);\n" for _ in range(k))+"}\n")
PY
echo "# synthetic: N tests, each one TEST_ASSERT_EQUAL_INT(v, 5); names test_case_NNN"
for n in 1 10 20 40; do echo "tests=$n flash=$(flash_of cost-t$n tests_$n $D)"; done
for kind in int str true; do echo "# one test with K x TEST_ASSERT_$kind"; for k in 1 10 20 40; do echo "asserts=$k flash=$(flash_of cost-a$kind$k asserts_${kind}_$k $D)"; done; done
