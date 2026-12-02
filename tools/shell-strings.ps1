param([string]$Catalog,[string]$OutputPath)
$ErrorActionPreference='Stop'
$doc=New-Object System.Xml.XmlDocument
$doc.Load($Catalog)
$english=$doc.SelectSingleNode('/locales/locale[@tag="en"]')
if(!$english){throw 'Missing English fallback'}
$keys=@($english.SelectNodes('*') | ForEach-Object {$_.LocalName})
$lines=New-Object 'System.Collections.Generic.List[string]'
$seen=@{}
$seenTags=@{}
foreach($entry in $doc.SelectNodes('/locales/locale')){
    $tag=$entry.GetAttribute('tag')
    if(!$tag -or $seenTags.ContainsKey($tag)){throw "Invalid or duplicate locale: $tag"}
    $seenTags[$tag]=$true
    if($entry.SelectNodes('*').Count -ne $keys.Count){throw "Unexpected translation keys: $tag"}
    foreach($key in $keys){
        $node=$entry.SelectSingleNode($key)
        if(!$node -or [string]::IsNullOrWhiteSpace($node.InnerText)){throw "Missing translation: $tag/$key"}
        $fmt='\{[^}]*\}'
        if((([regex]::Matches($node.InnerText,$fmt)).Value -join ',') -ne (([regex]::Matches($english.SelectSingleNode($key).InnerText,$fmt)).Value -join ',')){
            throw "Mismatched format parameters: $tag/$key"
        }
    }
    $title=$entry.SelectSingleNode('name').InnerText.Replace('\','\\').Replace('"','""')
    foreach($hex in $entry.GetAttribute('langids').Split(' ')){
        if($hex -notmatch '^[0-9a-f]{4}$' -or $seen.ContainsKey($hex)){throw "Invalid or duplicate LANGID: $tag/$hex"}
        $seen[$hex]=$true
        $id=[Convert]::ToUInt16($hex,16)
        $lines.Add(('LANGUAGE 0x{0:x}, 0x{1:x}' -f ($id -band 0x3ff),($id -shr 10)))
        $lines.Add('STRINGTABLE'); $lines.Add('BEGIN')
        $lines.Add(('  101 L"{0}"' -f $title)); $lines.Add('END')
    }
}
[IO.File]::WriteAllLines($OutputPath,$lines,[Text.UTF8Encoding]::new($false))
