# CP/M-ARM BASIC

The default kit includes `BASIC.ARM` and `SQUARES.BAS` on B:. From the
CP/M prompt, enter `B:` and run `BASIC SQUARES.BAS`. It prints 1, 4 and 9
and leaves you at the BASIC prompt. Enter `SYSTEM` to return to CP/M.

```text
B>BASIC
Ok
10 FOR I=1 TO 3
20 PRINT I*I
30 NEXT I
RUN
SAVE "C:SQUARES.BAS",A
NEW
LOAD "C:SQUARES.BAS"
LIST
RUN
SYSTEM
```

Enter a line number alone to delete that line. Press Ctrl-C to exit a
running program or cancel console input. The in-memory program is still
available at the BASIC prompt. Add a drive prefix to read or write a file
on another disk. Without it, BASIC uses the current drive and user area.

| Area | Included |
|---|---|
| Direct mode | `PRINT` or `?`, assignment, `LIST`, `NEW`, `RUN`, `LOAD`, `SAVE`, `SYSTEM` |
| Programs | `LET`, `INPUT`, `LINE INPUT`, `IF … THEN`, `FOR … TO … STEP`, `NEXT`, `GOTO`, `GOSUB`, `RETURN`, `DATA`, `READ`, `RESTORE`, `REM`, `END`, `STOP` |
| Values | Single precision, 16-bit integer assignments using `%`, strings using `$`, `DIM` for one-dimensional arrays, arithmetic, comparison, `AND`, `OR`, `NOT` |
| Sequential files | `OPEN "O",#1,"C:NOTE.TXT"`, or `OPEN "C:NOTE.TXT" FOR OUTPUT AS #1`, and the equivalent `I` or `INPUT` forms. Use `PRINT #1`, `LINE INPUT #1`, `EOF(1)` and `CLOSE #1`. |

There are up to 4,096 lines, with line numbers from 1 through 65,529, 255
input bytes per line, 127 bytes per string, 128 variables, seven open
data files and 32 nested FOR/GOSUB frames. Exponentiation takes small
integer exponents. ASCII source accepts LF, CRLF and CP/M EOF padding.
SAVE writes CP/M CRLF and Ctrl-Z. LOAD checks the numbered source and
rejects invalid text, overlong lines and invalid numeric or string tokens
before replacing the current program. Statement errors are reported during
execution with the line number. SAVE and output CLOSE use CLIB's staged
file replacement and media sync. A backup collision or failed write leaves the
current program available.

This is an initial source-guided C implementation. It follows the line
lookup, execution loop, expression precedence and FOR/GOSUB conventions
from Microsoft's 1983 GW-BASIC. It uses IEEE single precision and ASCII
source interchange. Tokenized files, Microsoft Binary Format arithmetic,
random-access files, graphics, and a full GW-BASIC or BASIC-80 language
match are deferred. A licensed BASIC-80 5.21 interoperability run is
still pending. [Microsoft's original GW-BASIC source](https://github.com/microsoft/GW-BASIC/tree/edf82c2ebf6bfe099c2054e0ae125c3efe5769c4)

`make basic` builds the AArch32 transient. `make check-basic` checks the
source archive, licence and exact application-disk records. `make qemu-basic`
exercises the interpreter through the real CCP. `make apps-disk` stages a
versioned B: image with both BASIC and MicroEMACS.
