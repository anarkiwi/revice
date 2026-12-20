# Verify aseqdump output from the SID volume ramp in README.md.
function fail(message) {
    print "ASID check failed at line " NR ": " message > "/dev/stderr"
    failed = 1
    exit 1
}

$2 == "System" && $3 == "exclusive" && $4 == "F0" && $5 == "2D" {
    if ($NF != "F7") fail("unterminated SysEx")
    if ($6 == "4C") {
        if (active || NF != 7) fail("unexpected start")
        active = 1
        count = 0
        mode = ""
    } else if (!active) {
        fail("missing start")
    } else if ($6 == "4D") {
        if (count != 15 || NF != 7) fail("received " count " of 15 updates")
        active = 0
        print "ASID " mode " verified " count "/15 volume changes"
        runs++
    } else {
        if (!mode) mode = $6
        if ($6 != mode) fail("mixed message formats")
        if (mode == "6C") {
            if (NF != 9 || $7 != "18") fail("wrong short register")
        } else if (mode == "4E") {
            if (NF != 16 || $7 $8 $9 $10 $11 $12 $13 $14 != "0000000100000000")
                fail("wrong register masks")
        } else fail("unexpected command")
        if ($(NF-1) != sprintf("%02X", ++count)) fail("wrong volume")
    }
}

END {
    if (!failed && (active || !runs)) fail("incomplete capture")
}
