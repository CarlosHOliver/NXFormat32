$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()

$form = [Windows.Forms.Form]::new()
$form.Text = 'NXFormat32'
$form.ClientSize = [Drawing.Size]::new(510, 218)
$form.FormBorderStyle = 'FixedDialog'
$form.MaximizeBox = $false
$form.StartPosition = 'CenterScreen'
$form.Font = [Drawing.Font]::new('Segoe UI', 10)
$form.AutoScaleMode = 'Font'

$status = [Windows.Forms.Label]::new()
$status.SetBounds(20, 18, 418, 25)
$form.Controls.Add($status)

$cards = [Windows.Forms.ComboBox]::new()
$cards.DropDownStyle = 'DropDownList'
$cards.SetBounds(20, 45, 470, 28)
$form.Controls.Add($cards)

$clusterLabel = [Windows.Forms.Label]::new()
$clusterLabel.Text = 'Tamanho de cluster'
$clusterLabel.SetBounds(20, 91, 160, 24)
$form.Controls.Add($clusterLabel)

$cluster = [Windows.Forms.ComboBox]::new()
$cluster.DropDownStyle = 'DropDownList'
$cluster.SetBounds(183, 87, 115, 28)
[void]$cluster.Items.Add('32 KiB')
[void]$cluster.Items.Add('64 KiB')
$cluster.SelectedIndex = 0
$form.Controls.Add($cluster)

$help = [Windows.Forms.Button]::new()
$help.Text = '[?]'
$help.AccessibleName = 'Ajuda sobre tamanhos de cluster'
$help.SetBounds(310, 86, 48, 31)
$help.Add_Click({ [void][Windows.Forms.MessageBox]::Show($form, $env:NXFORMAT_HELP, 'Ajuda do NXFormat32') })
$form.Controls.Add($help)

$format = [Windows.Forms.Button]::new()
$format.Text = 'FORMAT'
$format.SetBounds(365, 128, 125, 41)
$format.Enabled = $false
$form.Controls.Add($format)

$credit = [Windows.Forms.LinkLabel]::new()
$credit.Text = $env:NXFORMAT_CREDITS
$credit.SetBounds(20, 182, 470, 24)
$credit.Add_LinkClicked({ Start-Process 'https://github.com/CarlosHOliver' })
$form.Controls.Add($credit)

$script:snapshot = ''
$script:current = @()
function Display-NXCard($item) {
    '{0} · {1:N1} GB · {2}:' -f $item.Name, ($item.Bytes / 1000000000), $item.Id
}

function Update-NXCards {
    try {
        $found = @(Get-NXCard)
        $json = ConvertTo-Json -InputObject $found -Compress
        if ($json -cne $script:snapshot) {
            $selected = if ($cards.SelectedIndex -ge 0) {
                ConvertTo-Json -InputObject $script:current[$cards.SelectedIndex] -Compress
            }
            $cards.Items.Clear()
            $script:current = $found
            $script:snapshot = $json
            foreach ($item in $found) {
                $index = $cards.Items.Add((Display-NXCard $item))
                if ((ConvertTo-Json -InputObject $item -Compress) -ceq $selected) {
                    $cards.SelectedIndex = $index
                }
            }
            if ($cards.SelectedIndex -lt 0 -and $found.Count -eq 1) { $cards.SelectedIndex = 0 }
        }
        $status.Text = if ($found.Count) { 'Selecione o cartão SD' } else { 'Insira um cartão SD compatível.' }
    } catch {
        $script:snapshot = ''
        $script:current = @()
        $cards.Items.Clear()
        $status.Text = 'Falha ao consultar os cartões SD.'
    }
    $format.Enabled = $cards.SelectedIndex -ge 0
}

$timer = [Windows.Forms.Timer]::new()
$timer.Interval = 2000
$timer.Add_Tick({ if (!$cards.DroppedDown) { Update-NXCards } })
$cards.Add_SelectedIndexChanged({ $format.Enabled = $cards.SelectedIndex -ge 0 })
$form.Add_Shown({ Update-NXCards; $timer.Start() })

$format.Add_Click({
    $timer.Stop()
    try {
        $selected = $script:current[$cards.SelectedIndex]
        $size = $cluster.SelectedItem.Split(' ')[0]
        $warning = "$(Display-NXCard $selected)`nFAT32 · $size KiB`n`n" +
            "Todos os dados da partição serão apagados. A operação é irreversível.`n" +
            "Faça um backup antes de continuar.`n`nDeseja formatar?"
        $choice = [Windows.Forms.MessageBox]::Show($form, $warning, 'Confirmar formatação',
            'YesNo', 'Warning', 'Button2')
        if ($choice -ne 'Yes') { return }

        $status.Text = 'Formatando o cartão…'
        $form.UseWaitCursor = $true
        $form.Refresh()
        $json = ConvertTo-Json -InputObject $selected -Compress
        $token = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($json))
        $start = [Diagnostics.ProcessStartInfo]::new($env:NXFORMAT_EXE)
        $start.UseShellExecute = $false
        $start.CreateNoWindow = $true
        $start.RedirectStandardError = $true
        $start.StandardErrorEncoding = [Text.Encoding]::UTF8
        $prefix = if ($env:NXFORMAT_DLL) { '"' + $env:NXFORMAT_DLL + '" ' } else { '' }
        $start.Arguments = "$prefix--format $token $size"
        $process = [Diagnostics.Process]::Start($start)
        try {
            $errorMessage = $process.StandardError.ReadToEnd()
            $process.WaitForExit()
            if ($process.ExitCode -ne 0) { throw $errorMessage }
        } finally { $process.Dispose() }
        [void][Windows.Forms.MessageBox]::Show($form, 'Formatação concluída. O cartão está em FAT32.', 'NXFormat32')
    } catch {
        [void][Windows.Forms.MessageBox]::Show($form, "A formatação não foi concluída.`n`n$_", 'NXFormat32',
            'OK', 'Error')
    } finally {
        $form.UseWaitCursor = $false
        Update-NXCards
        $timer.Start()
    }
})

try { [void]$form.ShowDialog() }
finally { $timer.Dispose(); $form.Dispose() }
