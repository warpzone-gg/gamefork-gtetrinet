# SPDX-License-Identifier: GPL-2.0-or-later
# Kept ASCII-only: Windows PowerShell 5.1 reads a BOM-less script in the ANSI code page,
# so letters beyond ASCII are \uXXXX escapes, turned into text by [regex]::Unescape.
$ErrorActionPreference = 'Stop'

function Get-Language {
    # The game's own saved choice (Options -> Language) wins, then the Windows UI language.
    $known = @('en', 'de', 'fr', 'es', 'zh', 'ru')
    $saved = Join-Path $env:APPDATA 'gtetrinet-ng\gtetrinet-ng\settings.ini'
    $choice = Get-Content $saved -ErrorAction SilentlyContinue | Where-Object { $_ -like 'lang=*' } | Select-Object -Last 1
    if ($choice) {
        $c = $choice.Substring(5, [Math]::Min(2, $choice.Length - 5))
        if ($known -contains $c) { return $c }
    }
    $ui = (Get-UICulture).TwoLetterISOLanguageName
    if ($known -contains $ui) { return $ui }
    return 'en'
}

# crashed, could not start, a report was sent, no report: en, de, fr, es, zh-Hans, ru
$messages = @{
    'en' = @('GTetrinet NG closed unexpectedly (code {0}).', 'GTetrinet NG could not be started. Please extract the whole ZIP and run Play.cmd again.', ' An anonymous fault report without personal data was sent; updates usually fix such faults.', ' Please try again or check for a newer version.')
    'de' = @('GTetrinet NG wurde unerwartet beendet (Code {0}).', 'GTetrinet NG konnte nicht gestartet werden. Bitte entpacke das ZIP vollst\u00e4ndig und starte Play.cmd erneut.', ' Ein anonymer Fehlerbericht ohne pers\u00f6nliche Daten wurde gesendet; Updates beheben solche Fehler meist.', ' Bitte versuche es noch einmal oder pr\u00fcfe, ob es eine neue Version gibt.')
    'fr' = @('GTetrinet NG s''est ferm\u00e9 de fa\u00e7on inattendue (code {0}).', 'GTetrinet NG n''a pas pu d\u00e9marrer. Extrais tout le ZIP et relance Play.cmd.', ' Un rapport d''erreur anonyme sans donn\u00e9es personnelles a \u00e9t\u00e9 envoy\u00e9 ; les mises \u00e0 jour corrigent souvent ces erreurs.', ' R\u00e9essaie ou v\u00e9rifie s''il existe une version plus r\u00e9cente.')
    'es' = @('GTetrinet NG se cerr\u00f3 de forma inesperada (c\u00f3digo {0}).', 'GTetrinet NG no pudo arrancar. Extrae el ZIP completo y vuelve a ejecutar Play.cmd.', ' Se envi\u00f3 un informe de error an\u00f3nimo sin datos personales; las actualizaciones suelen corregir estos errores.', ' Int\u00e9ntalo de nuevo o mira si hay una versi\u00f3n m\u00e1s nueva.')
    'zh' = @('GTetrinet NG \u610f\u5916\u5173\u95ed\uff08\u4ee3\u7801 {0}\uff09\u3002', 'GTetrinet NG \u65e0\u6cd5\u542f\u52a8\u3002\u8bf7\u5b8c\u6574\u89e3\u538b ZIP \u540e\u91cd\u65b0\u8fd0\u884c Play.cmd\u3002', '\u5df2\u53d1\u9001\u4e00\u4efd\u4e0d\u542b\u4e2a\u4eba\u6570\u636e\u7684\u533f\u540d\u9519\u8bef\u62a5\u544a\uff1b\u66f4\u65b0\u901a\u5e38\u4f1a\u4fee\u590d\u6b64\u7c7b\u9519\u8bef\u3002', '\u8bf7\u91cd\u8bd5\uff0c\u6216\u68c0\u67e5\u662f\u5426\u6709\u65b0\u7248\u672c\u3002')
    'ru' = @('GTetrinet NG \u043d\u0435\u043e\u0436\u0438\u0434\u0430\u043d\u043d\u043e \u0437\u0430\u043a\u0440\u044b\u043b\u0441\u044f (\u043a\u043e\u0434 {0}).', '\u041d\u0435 \u0443\u0434\u0430\u043b\u043e\u0441\u044c \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0442\u044c GTetrinet NG. \u0420\u0430\u0441\u043f\u0430\u043a\u0443\u0439 ZIP \u043f\u043e\u043b\u043d\u043e\u0441\u0442\u044c\u044e \u0438 \u0441\u043d\u043e\u0432\u0430 \u0437\u0430\u043f\u0443\u0441\u0442\u0438 Play.cmd.', ' \u041e\u0442\u043f\u0440\u0430\u0432\u043b\u0435\u043d \u0430\u043d\u043e\u043d\u0438\u043c\u043d\u044b\u0439 \u043e\u0442\u0447\u0451\u0442 \u043e\u0431 \u043e\u0448\u0438\u0431\u043a\u0435 \u0431\u0435\u0437 \u043b\u0438\u0447\u043d\u044b\u0445 \u0434\u0430\u043d\u043d\u044b\u0445; \u043e\u0431\u043d\u043e\u0432\u043b\u0435\u043d\u0438\u044f \u043e\u0431\u044b\u0447\u043d\u043e \u0438\u0441\u043f\u0440\u0430\u0432\u043b\u044f\u044e\u0442 \u0442\u0430\u043a\u0438\u0435 \u043e\u0448\u0438\u0431\u043a\u0438.', ' \u041f\u043e\u043f\u0440\u043e\u0431\u0443\u0439 \u0435\u0449\u0451 \u0440\u0430\u0437 \u0438\u043b\u0438 \u043f\u0440\u043e\u0432\u0435\u0440\u044c, \u0435\u0441\u0442\u044c \u043b\u0438 \u043d\u043e\u0432\u0430\u044f \u0432\u0435\u0440\u0441\u0438\u044f.')
}

function Show-Fault([string]$text) {
    if ($env:GTN_NO_DIALOG -eq '1') { Write-Output $text; return }
    try {
        Add-Type -AssemblyName System.Windows.Forms
        [void][System.Windows.Forms.MessageBox]::Show($text, 'GTetrinet NG', 'OK', 'Warning')
    } catch { }
}

$code = 1
$started = $true
try {
    $process = Start-Process -FilePath (Join-Path $PSScriptRoot 'gtetrinet-ng.exe') -WorkingDirectory $PSScriptRoot -PassThru -Wait
    $code = $process.ExitCode
} catch { $code = 1; $started = $false }
if ($code -ne 0 -and $code -ne 2) {
    $m = $messages[(Get-Language)] | ForEach-Object { [regex]::Unescape($_) }
    if ($started) { $text = $m[0] -f $code } else { $text = $m[1] }
    $text += $m[3]   # the game itself reports crashes to Warpzone on its next start
    Show-Fault $text
}
exit $code
