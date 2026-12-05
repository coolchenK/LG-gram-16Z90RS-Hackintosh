/*
 * LG gram Style 16 (16Z90RS): enable AppleACPIPlatform native S0ix Deep Idle
 * (_acpi_idle_kernel -> xcpm MWAIT C10) under macOS only.
 *
 * MacBookPro16,2 X86PlatformPlugin selects kIOPMSleepTypeDeepIdle (type 7),
 * but AppleACPIPlatform downgrades it to ACPI S3 unless \_SB.LPS0 evaluates
 * to integer 1. This Phoenix Raptor Lake-P firmware is Modern-Standby-only
 * (FADT LOW_POWER_S0_IDLE_CAPABLE=1, LPIT MWAIT 0x60 + SLP_S0) and cold-boots
 * on S3 resume (EFI 0x22 0x1f). Under Windows, _OSI("Darwin") is false and
 * LPS0 returns 0, leaving Windows Modern Standby untouched.
 */
DefinitionBlock ("", "SSDT", 2, "LGGRAM", "LPS0", 0x00000001)
{
    Scope (\_SB)
    {
        Method (LPS0, 0, NotSerialized)
        {
            If (_OSI ("Darwin"))
            {
                Return (One)
            }

            Return (Zero)
        }
    }
}
