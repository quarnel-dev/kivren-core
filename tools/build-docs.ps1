# SPDX-License-Identifier: MPL-2.0

#Requires -Version 7.0

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$docs = Join-Path $root 'docs'
$template = Join-Path $PSScriptRoot 'docs-template.html'

function EncodeHtml([string] $value) {
    return [System.Net.WebUtility]::HtmlEncode($value)
}

# Markdown is the source of truth. Include new top-level documentation files
# automatically after the explicitly ordered sections.
$entries = @(
    @{ File = 'docs/README.md'; Group = 'Getting started'; Id = 'overview'; Title = 'Overview' }
    @{ File = 'docs/installation.md'; Group = 'Getting started'; Id = 'installation'; Title = 'Installation' }
    @{ File = 'docs/configuration.md'; Group = 'Getting started'; Id = 'configuration'; Title = 'Configuration' }
    @{ File = 'docs/features.md'; Group = 'Getting started'; Id = 'features'; Title = 'Game features' }
    @{ File = 'docs/modding.md'; Group = 'Mod development'; Id = 'modding'; Title = 'Mod integration' }
    @{ File = 'docs/examples.md'; Group = 'Mod development'; Id = 'examples'; Title = 'Examples' }
    @{ File = 'docs/caching.md'; Group = 'Mod development'; Id = 'caching'; Title = 'VFS and caches' }
    @{ File = 'docs/architecture.md'; Group = 'Mod development'; Id = 'architecture'; Title = 'Architecture' }
    @{ File = 'src/modules/match/README.md'; Group = 'Mod development'; Id = 'match'; Title = 'Match loader' }
    @{ File = 'docs/diagnostics.md'; Group = 'Maintenance'; Id = 'diagnostics'; Title = 'Diagnostics' }
    @{ File = 'docs/benchmarks.md'; Group = 'Maintenance'; Id = 'benchmarks'; Title = 'Benchmarks' }
    @{ File = 'docs/development.md'; Group = 'Maintenance'; Id = 'development'; Title = 'Build and test' }
)

foreach ($file in Get-ChildItem -LiteralPath $docs -Filter '*.md' -File | Sort-Object Name) {
    if ($entries.File -contains "docs/$($file.Name)") { continue }

    $title = (Get-Content -LiteralPath $file.FullName -TotalCount 1) -replace '^#\s+', ''
    $entries += @{
        File = "docs/$($file.Name)"
        Group = 'Additional documentation'
        Id = $file.BaseName.ToLowerInvariant() -replace '[^a-z0-9_-]', '-'
        Title = $title
    }
}

$known = @{}
foreach ($entry in $entries) {
    $path = [IO.Path]::GetFullPath((Join-Path $root $entry.File))
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing document: $path" }
    if ($known.Values -contains $entry.Id) { throw "Duplicate document id: $($entry.Id)" }
    $known[$path] = $entry.Id
}

$navigation = [Text.StringBuilder]::new()
$pages = [Text.StringBuilder]::new()
$group = ''

foreach ($entry in $entries) {
    $id = 'doc-' + $entry.Id
    $title = EncodeHtml $entry.Title
    $path = [IO.Path]::GetFullPath((Join-Path $root $entry.File))
    $source = EncodeHtml ([IO.Path]::GetRelativePath($docs, $path).Replace('\', '/'))
    $directory = Split-Path $path -Parent
    $html = (ConvertFrom-Markdown -Path $path).Html

    # Namespace heading ids to avoid collisions between separate Markdown files.
    $html = [regex]::Replace($html, '(?<=\sid=")([^"]+)(?=")', { param($m) "$id--$($m.Value)" })

    # Route document links in the offline view. Other relative file links remain
    # relative to docs/, regardless of the source Markdown file's directory.
    $html = [regex]::Replace($html, 'href="([^"]+)"', {
        param($m)
        $href = [System.Net.WebUtility]::HtmlDecode($m.Groups[1].Value)

        if ($href.StartsWith('#')) { return 'href="#' + $id + '--' + (EncodeHtml $href.Substring(1)) + '"' }
        if ($href -match '^[a-zA-Z][a-zA-Z0-9+.-]*:|^//') { return $m.Value }

        $parts = $href.Split('#', 2)
        $target = [IO.Path]::GetFullPath((Join-Path $directory ([Uri]::UnescapeDataString($parts[0]))))
        if ($known.ContainsKey($target)) {
            $anchor = if ($parts.Length -eq 2) { "--$($parts[1])" } else { '' }
            return 'href="#doc-' + $known[$target] + (EncodeHtml $anchor) + '"'
        }

        $relative = [IO.Path]::GetRelativePath($docs, $target).Replace('\', '/')
        if ($parts.Length -eq 2) { $relative += '#' + $parts[1] }
        return 'href="' + (EncodeHtml $relative) + '"'
    })

    if ($entry.Group -ne $group) {
        $group = $entry.Group
        [void] $navigation.AppendLine('<div class="group">' + (EncodeHtml $group) + '</div>')
    }
    [void] $navigation.AppendLine('<a href="#' + $id + '">' + $title + '</a>')
    $hidden = if ($entry.Id -eq 'overview') { '' } else { ' hidden' }
    [void] $pages.AppendLine('<article id="' + $id + '" data-title="' + $title + '" data-source="' + $source + '"' + $hidden + '>')
    [void] $pages.AppendLine($html)
    [void] $pages.AppendLine('</article>')
}

$script = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'docs-script.js')).TrimEnd()
$output = [IO.File]::ReadAllText($template).
    Replace('@@NAVIGATION@@', $navigation.ToString()).
    Replace('@@PAGES@@', $pages.ToString()).
    Replace('@@SCRIPT@@', $script)
$destination = Join-Path $docs 'index.html'
[IO.File]::WriteAllText($destination, $output, [Text.UTF8Encoding]::new($false))
Write-Host "Generated $destination ($($entries.Count) pages)"
