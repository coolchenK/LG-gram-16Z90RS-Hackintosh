/*
 * LG gram Style 16 (16Z90RS): S0ix Deep Idle lid wake + EC DPTF _Q6C storm disarm (macOS only).
 *
 * 1. LID0.PRW0 (arm EC GPE 0x6E for S0ix Deep Idle):
 *    OEM SSDT-2 defines:
 *      \_SB.PC00.LPCB.LGEC._GPE = 0x6E
 *      \_SB.PC00.LPCB.LGEC.LID0._PRW = { 0x18, 0x03 }  (S3-only legacy GPE)
 *      \_SB.PC00.LPCB.LGEC._Q42 -> Notify (LID0, 0x80) (lid open/close via EC GPE 0x6E)
 *      \_SB.PC00.LPCB.LGEC._Q08/_Q91/_Q92 -> Notify (\_SB.PBTN, 0x80/0x02)
 *    AppleACPIPlatformExpert::initDevicePowerManagement evaluates optional PRW0 on devices
 *    with _PRW, stores it in DeviceVars+0x50 ("acpi-wake-s0-gpe"), marks GPE 0x6E wake-capable,
 *    and arms it in updateWakeDevices(state=0, sstate=0) while keeping S3 _PRW (0x18) intact.
 *
 * 2. LGEC._Q6C (disarm 2 Hz DPTF SEN1/SEN2 auxiliary thermal trip EC SCI storm):
 *    Paired with OpenCore ACPI->Patch renaming OEM SSDT-5 Method(_Q6C,0,NotSerialized)
 *    (unique 8-byte pattern 14 4E 0D 5F 51 36 43 00) to XQ6C.
 *    Without Intel's Windows DPTF driver (INTC10A1), SEN1 (TSI=0) and SEN2 (TSI=1) trip
 *    thresholds are never programmed, causing the EC to assert GPE 0x6E / _Q6C every 500 ms
 *    (637-845 IRQ 9 SCIs/sec at idle) and immediately wake Deep Idle on LID0 in <500 ms.
 *    Under macOS (_OSI("Darwin")), the first _Q6C sets wide safe trip thresholds [1C, 125C]
 *    via ECMD(0x4A) for SEN1 and SEN2, clears LGEC.DPTF = 0, and clears TSSR = 0.
 *    Under Windows, _OSI("Darwin") is false: PRW0 returns Zero and _Q6C delegates to XQ6C().
 * 3. PC00.DPOF (prevent ADL/RPL Type-C IOM DPOF latch in PEPD._DSM fn 5):
 *    Paired with OpenCore ACPI->Patch renaming SSDT-11 IOMR field DPOF (unique 10-byte
 *    pattern TACK,1;DPOF,1 = 54 41 43 4B 01 44 50 4F 46 01) to XDPO.
 *    Writing hardware IOMR+0x40 bit 17 (DPOF=1) during PEPD._DSM fn 5 on ADL/RPL latches
 *    the Type-C IOM until reboot, collapsing package PC6 (31% -> 0%) and risking GPE 0x6D.
 *    A plain RAM Name(DPOF, Zero) absorbs PEPD._DSM's DPOF writes cleanly.
 */
DefinitionBlock ("", "SSDT", 2, "LGGRAM", "LIDPRW0", 0x00000003)
{
    External (_SB_.PC00, DeviceObj)
    External (_SB_.PC00.LPCB.LGEC, DeviceObj)
    External (_SB_.PC00.LPCB.LGEC.LID0, DeviceObj)
    External (_SB_.PC00.LPCB.LGEC.ECAV, IntObj)
    External (_SB_.PC00.LPCB.LGEC.PATM, MutexObj)
    External (_SB_.PC00.LPCB.LGEC.DPTF, FieldUnitObj)
    External (_SB_.PC00.LPCB.LGEC.TSI_, FieldUnitObj)
    External (_SB_.PC00.LPCB.LGEC.HYST, FieldUnitObj)
    External (_SB_.PC00.LPCB.LGEC.TSLT, FieldUnitObj)
    External (_SB_.PC00.LPCB.LGEC.TSHT, FieldUnitObj)
    External (_SB_.PC00.LPCB.LGEC.TSSR, FieldUnitObj)
    External (_SB_.PC00.LPCB.LGEC.ECRD, MethodObj)    // 1 Arguments
    External (_SB_.PC00.LPCB.LGEC.ECWT, MethodObj)    // 2 Arguments
    External (_SB_.PC00.LPCB.LGEC.ECMD, MethodObj)    // 1 Arguments
    External (_SB_.PC00.LPCB.LGEC.XQ6C, MethodObj)    // 0 Arguments

    Scope (\_SB.PC00.LPCB.LGEC.LID0)
    {
        Method (PRW0, 0, NotSerialized)
        {
            If (_OSI ("Darwin"))
            {
                Return (Package (0x02)
                {
                    0x6E,
                    0x03
                })
            }

            Return (Zero)
        }
    }

    Scope (\_SB.PC00.LPCB.LGEC)
    {
        Name (Q6CD, Zero)

        Method (_Q6C, 0, NotSerialized)
        {
            If (_OSI ("Darwin"))
            {
                If ((Q6CD == Zero))
                {
                    If (\_SB.PC00.LPCB.LGEC.ECAV)
                    {
                        Local0 = Acquire (PATM, 0x0064)
                        If ((Local0 == Zero))
                        {
                            /* Disarm SEN1 (TSI=0) auxiliary thermal trips: [1C, 125C] */
                            ECWT (Zero, RefOf (TSI))
                            ECWT (0x02, RefOf (HYST))
                            ECWT (0x01, RefOf (TSLT))
                            ECWT (0x7D, RefOf (TSHT))
                            ECMD (0x4A)

                            /* Disarm SEN2 (TSI=1) auxiliary thermal trips: [1C, 125C] */
                            ECWT (One, RefOf (TSI))
                            ECWT (0x02, RefOf (HYST))
                            ECWT (0x01, RefOf (TSLT))
                            ECWT (0x7D, RefOf (TSHT))
                            ECMD (0x4A)

                            /* Mark DPTF inactive in EC (matches SSDT-5 _OSC off-path) */
                            ECWT (Zero, RefOf (DPTF))

                            Release (PATM)
                            Q6CD = One
                        }
                    }
                }

                If (\_SB.PC00.LPCB.LGEC.ECAV)
                {
                    Local1 = ECRD (RefOf (TSSR))
                    If ((Local1 != Zero))
                    {
                        ECWT (Zero, RefOf (TSSR))
                    }
                }
            }
            ElseIf (CondRefOf (XQ6C))
            {
                XQ6C ()
            }
        }
    }

    Scope (\_SB.PC00)
    {
        Name (DPOF, Zero)
    }
}
