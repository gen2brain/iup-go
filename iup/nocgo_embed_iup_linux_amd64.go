//go:build (!cgo || nocgo) && !js && !extlib && !qt6 && linux && amd64

package iup

import _ "embed"

//go:embed libs/linux_amd64/libiup.so.gz
var embIupLinuxAmd64 []byte

var _ = regEmbed("iup", embIupLinuxAmd64)
