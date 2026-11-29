#!/bin/bash
# Interactive smoke tests for the StackDesk TUI, driven through a pty by
# util-linux `script`. Run from the repository root on Linux.
set -u
cd "$(dirname "$0")/.." || exit 1
fails=0
check() { # check <ok:0|1> <name>
  if [ "$1" -eq 0 ]; then echo "PASS $2"; else echo "FAIL $2"; fails=$((fails+1)); fi
}
plain() { sed -e 's/\x1b\[[0-9;?]*[A-Za-z]//g' -e 's/\r//g' "$1" 2>/dev/null; }

# ---- A: start, draw the overview, quit with F10 -------------------------
rm -f /tmp/tuiA.db /tmp/tuiA.db.bak; rm -rf /tmp/tuiA.db.lock
( sleep 1; printf '\033[21~'; sleep 0.3; printf '\n' ) |
  timeout 15 script -q -e -c "./stackdesk --db /tmp/tuiA.db --seed --date 2026-11-01" /tmp/tuiA.log >/dev/null 2>&1
status=$?
plain /tmp/tuiA.log > /tmp/tuiA.txt
check "$([ "$status" -eq 0 ] && echo 0 || echo 1)" "TUI starts and quits with F10 (exit $status)"
grep -q 'StackDesk' /tmp/tuiA.txt; check $? "TUI draws the StackDesk header"
grep -q 'Library totals' /tmp/tuiA.txt; check $? "TUI draws the overview totals"

# ---- B: help overlay opens with F1 and closes with Escape ---------------
rm -f /tmp/tuiB.db /tmp/tuiB.db.bak; rm -rf /tmp/tuiB.db.lock
( sleep 1; printf '\033[11~'; sleep 0.5; printf '\033'; sleep 0.3; printf '\033[21~'; sleep 0.3; printf '\n' ) |
  timeout 15 script -q -e -c "./stackdesk --db /tmp/tuiB.db --seed --date 2026-11-01" /tmp/tuiB.log >/dev/null 2>&1
status=$?
plain /tmp/tuiB.log > /tmp/tuiB.txt
check "$([ "$status" -eq 0 ] && echo 0 || echo 1)" "help overlay opens and closes (exit $status)"
grep -q 'keyboard guide' /tmp/tuiB.txt; check $? "help overlay shows the key guide"

# ---- C: switch role with F2 --------------------------------------------
rm -f /tmp/tuiC.db /tmp/tuiC.db.bak; rm -rf /tmp/tuiC.db.lock
( sleep 1; printf '\033[12~'; sleep 0.5; printf '\033[21~'; sleep 0.3; printf '\n' ) |
  timeout 15 script -q -e -c "./stackdesk --db /tmp/tuiC.db --seed --date 2026-11-01" /tmp/tuiC.log >/dev/null 2>&1
plain /tmp/tuiC.log > /tmp/tuiC.txt
grep -q 'Admin' /tmp/tuiC.txt; check $? "F2 switches the header to Admin mode"

# ---- D: borrow through the catalog and the modal form -------------------
rm -f /tmp/tuiD.db /tmp/tuiD.db.bak; rm -rf /tmp/tuiD.db.lock
(
  sleep 1
  printf '\033[B'          # Down: Catalog section
  sleep 0.2; printf '\r'   # Enter: focus the catalog panel
  sleep 0.2; printf '\033[B'          # Down: book list
  sleep 0.2; printf '\033[B\033[B\033[B'  # choose BK410
  sleep 0.2; printf '\t'   # Tab: action bar (Borrow)
  sleep 0.2; printf '\r'   # Enter: open the borrow form
  sleep 0.6; printf '\t'   # Tab: User ID field
  sleep 0.2; printf 'S03'  # type the user id
  sleep 0.3; printf '\t'   # Tab: Submit
  sleep 0.2; printf '\r'   # Enter: borrow
  sleep 0.8
  printf '\033[21~'; sleep 0.3; printf '\n'
) | timeout 25 script -q -e -c "./stackdesk --db /tmp/tuiD.db --seed --date 2026-11-01" /tmp/tuiD.log >/dev/null 2>&1
status=$?
plain /tmp/tuiD.log > /tmp/tuiD.txt
grep -q 'LOAN "BK410" "S03"' /tmp/tuiD.db 2>/dev/null; check $? "borrow form saves a new loan (exit $status)"
grep -q 'Borrowed BK410 to S03' /tmp/tuiD.txt; check $? "borrow form reports success in the footer"

# ---- E: non-interactive fallback keeps the line-based menu --------------
rm -f /tmp/tuiE.db /tmp/tuiE.db.bak; rm -rf /tmp/tuiE.db.lock
printf '1\n0\n' | timeout 10 ./stackdesk --db /tmp/tuiE.db --date 2026-11-01 > /tmp/tuiE.out 2>/tmp/tuiE.err
status=$?
check "$([ "$status" -eq 0 ] && echo 0 || echo 1)" "piped input falls back to the line menu (exit $status)"
grep -q 'Desk closed' /tmp/tuiE.out; check $? "piped fallback prints the closing message"
grep -q 'line-based menu' /tmp/tuiE.err; check $? "piped fallback explains the fallback"

# ---- F: an admin adds a book from the overview form --------------------
rm -f /tmp/tuiF.db /tmp/tuiF.db.bak; rm -rf /tmp/tuiF.db.lock
(
  sleep 1
  printf '\033[12~'        # F2: Admin mode
  sleep 0.4; printf '\r'   # Enter on the sidebar: focus the overview panel
  sleep 0.3; printf '\r'   # Enter on "Add book": open the form
  sleep 0.5
  printf 'BK900'; sleep 0.15; printf '\t'
  printf 'The Art of Testing'; sleep 0.15; printf '\t'
  printf 'Ada Test'; sleep 0.15; printf '\t'
  printf 'A test copy.'; sleep 0.15; printf '\t'
  printf '2'; sleep 0.15; printf '\t'
  sleep 0.2; printf '\r'   # Submit
  sleep 0.8
  printf '\033[21~'; sleep 0.3; printf '\n'
) | timeout 30 script -q -e -c "./stackdesk --db /tmp/tuiF.db --seed --date 2026-11-01" /tmp/tuiF.log >/dev/null 2>&1
status=$?
plain /tmp/tuiF.log > /tmp/tuiF.txt
grep -q 'BOOK "BK900"' /tmp/tuiF.db 2>/dev/null; check $? "admin adds a book through the overview form (exit $status)"
grep -q 'Added BK900' /tmp/tuiF.txt; check $? "add-book form reports success in the footer"

# ---- G: CSV export through the reports screen --------------------------
rm -f /tmp/report.csv /tmp/tuiG.db /tmp/tuiG.db.bak; rm -rf /tmp/report.csv /tmp/tuiG.db.lock
(
  sleep 1
  printf '\033[B\033[B\033[B\033[B\033[B'  # Reports section
  sleep 0.3; printf '\r'     # Enter: focus the reports panel
  sleep 0.3; printf '\t'     # Tab: action bar (first CSV button)
  sleep 0.2; printf '\033[C' # Right: all-users CSV
  sleep 0.2; printf '\r'     # Enter: export
  sleep 0.8
  printf '\033[21~'; sleep 0.3; printf '\n'
) | timeout 30 script -q -e -c "cd /tmp && '/mnt/d/library management system in C++/Stackdesk in Terminal/stackdesk' --db /tmp/tuiG.db --seed --date 2026-11-01" /tmp/tuiG.log >/dev/null 2>&1
status=$?
grep -q 'book_id,user_id,tier' /tmp/report.csv 2>/dev/null; check $? "reports screen exports all users to CSV (exit $status)"
plain /tmp/tuiG.log > /tmp/tuiG.txt
grep -q 'Wrote report.csv' /tmp/tuiG.txt; check $? "report export reports success in the footer"

echo "---------------------------------------------"
echo "TUI smoke tests: $((15-fails)) of 15 passed"
exit "$([ "$fails" -eq 0 ] && echo 0 || echo 1)"
