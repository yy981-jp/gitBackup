function Import-Config {
	param(
		[string]$Path
	)

	if (-not (Test-Path $Path)) {
		throw "config file not found: $Path"
	}

	try {
		$jsonText = Get-Content $Path -Raw -Encoding UTF8
		$config = $jsonText | ConvertFrom-Json
	}
	catch {
		throw "failed to parse json: $($_.Exception.Message)"
	}

	# 軽いバリデーション
	# if (-not $config.backupRoot) { throw "backupRoot missing" }
	# if (-not $config.repos) { throw "repos missing" }
	# if (-not $config.branch) { throw "branch missing" }
	# if (-not $config.remote) { throw "remote missing" }

	return $config
}



function Invoke-RepoBackup {
	param(
		$Config
	)

	$date = Get-Date -Format "yyyy/MM/dd"
	$commitMessage = "AUTO BACKUP $date"

	foreach ($repoPath in $Config.repos) {

		Write-Host "=============================="
		Write-Host "Processing repo: $repoPath"

		if (-not (Test-Path $repoPath)) {
			throw "Repo not found: $repoPath"
		}

		Push-Location $repoPath

		try {
			# git add
			git add -A
			if ($LASTEXITCODE -ne 0) { throw "git add failed" }

			# commit（変更がない場合はスキップ）
			git commit -m $commitMessage 2>$null
			if ($LASTEXITCODE -ne 0) {
				Write-Host "No changes to commit"
			}

			# gc
			# git gc
			# if ($LASTEXITCODE -ne 0) { throw "git gc failed" }

			# push
			git push $Config.remote $Config.branch
			if ($LASTEXITCODE -ne 0) { throw "git push failed" }

			Write-Host "Backup OK"
		}
		catch {
			Pop-Location
			throw "Error in repo: $repoPath -> $($_.Exception.Message)"
		}

		Pop-Location
	}
}



function Write-WinSCPScript {
	param(
		$config,
		$secret,
		[string]$SourcePath,
		[string]$RemotePath
	)

	$tempFile = Join-Path $env:TEMP "backup-upload.txt"

	$lines = @()
	$lines += "option confirm off"
	$lines += "open ftp://$($config.ftp.username):$($secret.ftpPassword)@$($config.ftp.host)"
	$lines += "put `"$SourcePath`" `"$RemotePath`""
	$lines += "close"
	$lines += "exit"

	Set-Content -Path $tempFile -Value $lines -Encoding ASCII

	return $tempFile
}



function main {
	pushd $PSScriptRoot
	$config = Import-Config ".\config.json"
	$secret = Import-Config ".\secret.json"

	# repo更新
	Invoke-RepoBackup $config

	# FTP write
	$SourcePath = Join-Path $env:TEMP "y9bk_archive.7z"
	$RemotePath = (Join-Path $config.ftp.remotePath archive.7z) -replace '\\','/'
	$scriptPath = Write-WinSCPScript $config $secret $SourcePath $RemotePath

	# 7z
	& C:\APP\7-Zip\7z.exe a -t7z "-p$($secret.sevenZipPassword)" -mhe=on -mx=0 $SourcePath $config.backupRoot
	if ($LASTEXITCODE -eq 0) {
		Write-Host "7z Success"
	} else {
		Write-Host "7z Failed"
		popd
		return 1
	}
	# Read-Host "Press Enter to continue"

	# FTP run
	& "$env:LOCALAPPDATA\Programs\WinSCP\WinSCP.com" /script=$scriptPath
	Remove-Item $scriptPath
	if ($LASTEXITCODE -eq 0) {
		Write-Host "FTP Success"
		Remove-Item $SourcePath
	} else {
		Write-Host "FTP Failed"
		popd
		return 1
	}

	Read-Host "Press Enter to continue"
	popd

} main