param([Parameter(Mandatory)][string]$Upstream, [Parameter(Mandatory)][string]$Port,
      [Parameter(Mandatory)][string]$OutputDir)
$ErrorActionPreference = 'Stop'
$Upstream = (Resolve-Path -LiteralPath $Upstream).ProviderPath
$Port = (Resolve-Path -LiteralPath $Port).ProviderPath
if ((Get-FileHash -LiteralPath $Upstream).Hash -ne '83469B72C10F2D35F9F6025C4E31C75AE7632E413165B46343749DE5A31FFF7C') {
    throw 'Expected the official GTAVXR 1.0.5 launcher.'
}
$dest = [IO.Directory]::CreateDirectory($OutputDir).FullName
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class GtavxrDeltaEncoder {
    [StructLayout(LayoutKind.Sequential)] public struct Input {public IntPtr start; public UIntPtr size; public int editable;}
    [DllImport("msdelta.dll", CharSet=CharSet.Unicode, ExactSpelling=true, SetLastError=true)]
    public static extern bool CreateDeltaW(long types,long setFlags,long resetFlags,string source,string target,string sourceOptions,string targetOptions,Input options,IntPtr time,uint algorithm,string output);
}
'@
$delta = Join-Path $dest 'GTAVXR-PSVR2.delta'
if (![GtavxrDeltaEncoder]::CreateDeltaW(1,0,0,$Upstream,$Port,$null,$null,(New-Object GtavxrDeltaEncoder+Input),[IntPtr]::Zero,0,$delta)) {
    throw (New-Object ComponentModel.Win32Exception)
}
@{release='1.0.5-psvr2.10'; upstream=(Get-FileHash -LiteralPath $Upstream).Hash;
  port=(Get-FileHash -LiteralPath $Port).Hash; delta=(Get-FileHash -LiteralPath $delta).Hash} |
    ConvertTo-Json | Set-Content -Encoding ASCII -LiteralPath (Join-Path $dest 'release.json')
