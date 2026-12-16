#!/bin/bash
# Usage: TLA2TOOLS=/path/to/tla2tools.jar ./run.sh [case ...]
# Runs TLC on every case below (or the named ones) and compares with the expected result.
# Full TLC output, including counterexample traces, goes to $OUT.
cd "$(dirname "$0")" || exit 1
JAR=${TLA2TOOLS:-$(ls -t ~/.vscode/extensions/tlaplus.vscode-ide-*/tools/tla2tools.jar 2>/dev/null | head -1)}
[ -f "$JAR" ] || { echo "Set TLA2TOOLS to the path of tla2tools.jar"; exit 1; }
OUT=${OUT:-${TMPDIR:-/tmp}/vending-tla}
mkdir -p "$OUT"
only=("$@"); bad=0

# tlc <case> <expect: pass|fail> <module> <BalMax> <extra cfg lines>
tlc() {
    local name=$1 expect=$2 module=$3 balmax=$4 extra=$5 got mark detail log="$OUT/$1.log"
    if [ ${#only[@]} -gt 0 ] && [[ " ${only[*]} " != *" $name "* ]]; then return; fi
    { cat base.cfg.in; echo "    BalMax = $balmax"; echo "$extra"; } > "$OUT/$name.cfg"
    java -XX:+UseParallelGC -cp "$JAR" tlc2.TLC -noGenerateSpecTE -workers auto \
        -metadir "$OUT/$name.states" -config "$OUT/$name.cfg" "$module.tla" > "$log" 2>&1
    if grep -q "No error has been found" "$log"; then got=pass
    elif grep -qE "is violated|were violated" "$log"; then got=fail
    else got=ERROR; fi
    if [ "$got" = "$expect" ]; then mark=ok; else mark=UNEXPECTED; bad=1; fi
    detail=$(grep -E "is violated|were violated" "$log" | head -1)
    [ -n "$detail" ] || detail="$(grep -oE "[0-9]+ distinct states found, 0 states left" "$log" | tail -1)"
    printf '%-18s %-5s (expected %s, %s) %s\n' "$name" "$got" "$expect" "$mark" "$detail"
    rm -rf "$OUT/$name.states"
}
# level <case> <expect> <module> <BalMax> <checks>      Ledger and Design on their own
level() { tlc "$1" "$2" "$3" "$4" "SYMMETRY Symmetry
CONSTRAINT Bounded
$5"; }
# firmware <case> <expect> <fixes> <BalMax> <checks>    safety: 2 coins, 4 commands
firmware() { tlc "$1" "$2" Firmware "$4" "    MaxQueue = 3
    MaxCoins = 2
    MaxCmds = 4
    Fixes = {$3}
SYMMETRY Symmetry
$5"; }
# progress <case> <expect> <fixes>    liveness: 1 coin, 3 commands, no symmetry (unsound here)
progress() { tlc "$1" "$2" Firmware 9 "    MaxQueue = 3
    MaxCoins = 1
    MaxCmds = 3
    Fixes = {$3}
PROPERTY DesignProgress"; }

ALL='"coins","result","session","buy"'
SAFE="INVARIANTS DesignTypeOK DesignNeverEmpty MotorOnlyRunsInSend
PROPERTY DesignDiagram"
REFINE="PROPERTY ImplementsDesign"
SESSION="INVARIANTS NewLoginSurvives SessionMatchesState"

# Level 1, and level 2 => level 1.  BalMax 2 makes the account limit reachable.
for cap in 9 2; do
level ledger-cap$cap pass Ledger $cap "INVARIANTS TypeOK Conserved"
level design-cap$cap pass Design $cap "INVARIANTS TypeOK NeverDispenseEmptySlot MoneyConserved
PROPERTIES FollowsDiagram ImplementsLedger"
done
# Level 3 => level 2, with all fixes
for cap in 9 2; do
firmware fixed-cap$cap pass "$ALL" $cap "$SAFE ImplementsDesign
$SESSION MotorOnlyRunsInSend"
done
progress fixed-progress pass "$ALL"
# Level 3 as written: the basics hold, the refinement does not
firmware asis-basic    pass "" 9 "$SAFE"
progress asis-progress pass ""
firmware asis-refine   fail "" 9 "$REFINE"
firmware asis-login    fail "" 9 "INVARIANT NewLoginSurvives"
firmware asis-session  fail "" 9 "INVARIANT SessionMatchesState"
# Leave one fix out: shows each is needed
firmware without-coins   fail '"result","session","buy"' 9 "$REFINE"
firmware without-result  fail '"coins","session","buy"' 2 "$REFINE"
firmware without-session fail '"coins","result","buy"' 9 "$REFINE"
firmware without-buy     fail '"coins","result","session"' 9 "$REFINE"
exit $bad
