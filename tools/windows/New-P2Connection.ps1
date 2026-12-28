<#
.SYNOPSIS
  Makes a Windows dial-up connection to a P2 that uses ppp_serial.spin2.

.DESCRIPTION
  Install p2ppp.inf first. The connection is like one made by hand, but with settings that fit a P2:
  - your internet traffic does not go through the P2 (no default gateway, IPv4 and IPv6)
  - Windows does not hang up when nothing happens; by hand, the default is after 20 minutes
  - Windows dials again if the line drops
  - no user name and no password
  The speed is the one in p2ppp.inf, 2000000 baud. No administrator rights are needed.

.EXAMPLE
  .\New-P2Connection.ps1
  Makes the connection "P2". Then connect with: rasdial P2

.EXAMPLE
  .\New-P2Connection.ps1 -Name P2 -Replace
  Changes a connection that exists already.

.NOTES
  Copyright (c) 2026 Terry E. Trapp, KE4PJW.  MIT License: see the file LICENSE.
#>
param(
    [string]$Name = 'P2',
    [string]$Device = 'P2 serial cable (PPP)',      # the name in p2ppp.inf
    [string]$Phonebook,                             # default: your own
    [switch]$Replace
)
$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class P2Ras {
    [DllImport("rasapi32", CharSet = CharSet.Unicode)]
    public static extern uint RasGetEntryPropertiesW(string book, string entry, byte[] p, ref int size, IntPtr dev, IntPtr devSize);
    [DllImport("rasapi32", CharSet = CharSet.Unicode)]
    public static extern uint RasSetEntryPropertiesW(string book, string entry, byte[] p, int size, IntPtr dev, int devSize);

    static void Num(byte[] b, int at, uint v) { BitConverter.GetBytes(v).CopyTo(b, at); }
    static void Text(byte[] b, int at, int bytes, string s) { Array.Clear(b, at, bytes); Encoding.Unicode.GetBytes(s).CopyTo(b, at); }

    public static bool Exists(string book, string entry) {
        if (book == "") book = null;              // PowerShell turns $null into an empty text
        int n = 0;
        return RasGetEntryPropertiesW(book, entry, null, ref n, IntPtr.Zero, IntPtr.Zero) == 603;   // 603: buffer too small
    }

    // The numbers are the places of the fields in the structure RASENTRY of ras.h
    public static uint Make(string book, string entry, string device) {
        if (book == "") book = null;              // PowerShell turns $null into an empty text
        int n = 0;
        RasGetEntryPropertiesW(null, "", null, ref n, IntPtr.Zero, IntPtr.Zero);
        byte[] b = new byte[n];
        Num(b, 0, (uint)n);
        uint r = RasGetEntryPropertiesW(null, "", b, ref n, IntPtr.Zero, IntPtr.Zero);      // the defaults of Windows
        if (r != 0) return r;
        Num(b, 4, 0);                               // dwfOptions: without RASEO_RemoteDefaultGateway
        Text(b, 38, 258, "1");                      // szLocalPhoneNumber: any number will do
        Num(b, 324, 4);                             // dwfNetProtocols: IPv4 only
        Num(b, 328, 1);                             // dwFramingProtocol: PPP
        Text(b, 1892, 34, "modem");                 // szDeviceType
        Text(b, 1926, 258, device);                 // szDeviceName
        Num(b, 3492, 0xFFFFFFFF);                   // dwIdleDisconnectSeconds: never
        Num(b, 3496, 1);                            // dwType: phone
        Num(b, 3500, 0);                            // dwEncryptionType: none
        uint o2 = BitConverter.ToUInt32(b, 4048);   // dwfOptions2
        Num(b, 4048, (o2 & ~0x2000u) | 0x100u);     // without RASEO2_IPv6RemoteDefaultGateway, with RASEO2_ReconnectIfDropped
        return RasSetEntryPropertiesW(book, entry, b, n, IntPtr.Zero, 0);
    }
}
'@

$book = $null
if ($Phonebook) {
    $book = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Phonebook)
    if (-not (Test-Path -LiteralPath $book)) { [IO.File]::WriteAllText($book, '') }
}
if (-not (Get-PnpDevice -Class Modem -PresentOnly -ErrorAction SilentlyContinue | Where-Object FriendlyName -eq $Device)) {
    throw "Windows has no device '$Device'. Install p2ppp.inf first: see GUIDE.md."
}
if ([P2Ras]::Exists($book, $Name) -and -not $Replace) {
    throw "There is a connection '$Name' already. Use -Replace to change it, or -Name for another one."
}
$r = [P2Ras]::Make($book, $Name, $Device)
if ($r) { throw "Windows did not make the connection: error $r" }
"Connection '$Name' is ready. Connect with:  rasdial `"$Name`""
