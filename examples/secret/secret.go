package main

import (
	"encoding/hex"

	"github.com/gen2brain/iup-go/iup"
)

func init() { iup.EntryPoint(main) }

func setStatus(text string) {
	iup.GetHandle("status").SetAttribute("TITLE", text)
}

func main() {
	iup.Open()
	defer iup.Close()

	secret := iup.Secret()
	secret.SetCallback("SECRET_CB", iup.SecretFunc(func(ih iup.Ihandle, request, status string, data []byte) int {
		switch {
		case status != "OK":
			text := request + ": " + status
			if status == "FAILED" {
				text += ", " + ih.GetAttribute("ERRORMESSAGE")
			}
			setStatus(text)
		case request == "RETRIEVE":
			iup.GetHandle("value").SetAttribute("VALUE", string(data))
			setStatus("Retrieved")
		case request == "MASTER":
			setStatus("Master: " + hex.EncodeToString(data))
		default:
			setStatus(request + ": OK")
		}
		return iup.DEFAULT
	}))

	text := func(handle, value string) iup.Ihandle {
		t := iup.Text().SetAttributes(`EXPAND=HORIZONTAL, VISIBLECOLUMNS=20`)
		t.SetAttribute("VALUE", value)
		t.SetHandle(handle)
		return t
	}

	request := func() {
		secret.SetAttribute("SERVICE", iup.GetHandle("service").GetAttribute("VALUE"))
		secret.SetAttribute("ACCOUNT", iup.GetHandle("account").GetAttribute("VALUE"))
	}

	store := iup.Button("Store").SetCallback("ACTION", iup.ActionFunc(func(ih iup.Ihandle) int {
		request()
		iup.SetBytes(secret, "STORE", []byte(iup.GetHandle("value").GetAttribute("VALUE")))
		return iup.DEFAULT
	}))

	retrieve := iup.Button("Retrieve").SetCallback("ACTION", iup.ActionFunc(func(ih iup.Ihandle) int {
		request()
		secret.SetAttribute("RETRIEVE", "YES")
		return iup.DEFAULT
	}))

	remove := iup.Button("Remove").SetCallback("ACTION", iup.ActionFunc(func(ih iup.Ihandle) int {
		request()
		secret.SetAttribute("REMOVE", "YES")
		return iup.DEFAULT
	}))

	master := iup.Button("Master").SetCallback("ACTION", iup.ActionFunc(func(ih iup.Ihandle) int {
		secret.SetAttribute("MASTER", "com.example.Secret")
		return iup.DEFAULT
	}))

	status := iup.Label("Available: " + secret.GetAttribute("AVAILABLE"))
	status.SetAttribute("EXPAND", "HORIZONTAL")
	status.SetHandle("status")

	dlg := iup.Dialog(
		iup.Vbox(
			iup.GridBox(
				iup.Label("Service"), text("service", "com.example.Secret"),
				iup.Label("Account"), text("account", "user@example.com"),
				iup.Label("Secret"), text("value", ""),
			).SetAttributes(`NUMDIV=2, GAPLIN=5, GAPCOL=10, ALIGNMENTLIN=ACENTER, EXPANDCHILDREN=HORIZONTAL`),
			iup.Hbox(store, retrieve, remove, master).SetAttributes(`GAP=5`),
			status,
		).SetAttributes(`GAP=10, MARGIN=10x10`),
	).SetAttributes(`TITLE="Secret"`)

	iup.Show(dlg)
	iup.MainLoop()
}
