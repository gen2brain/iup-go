package main

import (
	"fmt"
	"math"
	"math/rand"
	"time"

	"github.com/gen2brain/iup-go/iup"
)

const tile = 64

type frame struct {
	width, height int
	data          []byte
	dirty         bool
	pending       bool
	bar           int
	frames        int
}

var fb frame

func init() { iup.EntryPoint(main) }

func main() {
	iup.Open()
	defer iup.Close()

	resize(1920, 1080)

	cv := iup.Canvas().SetAttributes(`RASTERSIZE=640x360, EXPAND=YES, BORDER=NO`)
	cv.SetCallback("ACTION", iup.ActionFunc(actionCb))

	size := iup.List().SetAttributes(`DROPDOWN=YES, 1="1920x1080", 2="3840x2160", VALUE=1`)
	size.SetCallback("VALUECHANGED_CB", iup.ValueChangedFunc(func(ih iup.Ihandle) int {
		if ih.GetAttribute("VALUE") == "2" {
			resize(3840, 2160)
		} else {
			resize(1920, 1080)
		}
		iup.Update(cv)
		return iup.DEFAULT
	}))

	mode := iup.List().SetAttributes(`DROPDOWN=YES, 1="Full frame", 2="64x64 tiles", VALUE=1`)
	mode.SetCallback("VALUECHANGED_CB", iup.ValueChangedFunc(func(ih iup.Ihandle) int {
		fb.dirty = ih.GetAttribute("VALUE") == "2"
		return iup.DEFAULT
	}))

	fps := iup.Label("0 fps").SetAttributes(`SIZE=60x`)

	timer := iup.Timer().SetAttribute("TIME", "1000")
	timer.SetCallback("ACTION_CB", iup.TimerActionFunc(func(ih iup.Ihandle) int {
		fps.SetAttribute("TITLE", fmt.Sprintf("%d fps", fb.frames))
		fb.frames = 0
		return iup.DEFAULT
	}))

	iup.SetIdleFunc(func() int {
		if !fb.pending {
			fb.pending = true
			if fb.dirty {
				updateTile(cv)
			} else {
				updateBar()
				iup.Update(cv)
			}
		}
		return iup.DEFAULT
	})

	bar := iup.Hbox(iup.Label("Buffer:"), size, iup.Label("Update:"), mode, fps).SetAttributes(`ALIGNMENT=ACENTER, NGAP=6, NMARGIN=6x6`)
	dlg := iup.Dialog(iup.Vbox(bar, cv)).SetAttribute("TITLE", "IupDrawBitmap")
	dlg.SetCallback("CLOSE_CB", iup.CloseFunc(func(ih iup.Ihandle) int {
		iup.SetIdleFunc(nil)
		timer.SetAttribute("RUN", "NO")
		return iup.DEFAULT
	}))

	iup.Show(dlg)
	timer.SetAttribute("RUN", "YES")
	iup.MainLoop()
}

func resize(w, h int) {
	fb.width, fb.height = w, h
	fb.data = make([]byte, w*h*4)
	for y := 0; y < h; y++ {
		for x := 0; x < w; x++ {
			i := (y*w + x) * 4
			fb.data[i] = byte(x * 255 / w)
			fb.data[i+1] = byte(y * 255 / h)
			fb.data[i+2] = 128
		}
	}
}

func fill(x, y, w, h int, b, g, r byte) {
	for yy := y; yy < y+h; yy++ {
		row := fb.data[(yy*fb.width+x)*4 : (yy*fb.width+x+w)*4]
		for i := 0; i < len(row); i += 4 {
			row[i], row[i+1], row[i+2] = b, g, r
		}
	}
}

func updateBar() {
	t := byte(time.Now().UnixMilli() / 8)
	fill(fb.bar, 0, 16, fb.height, t, 255-t, 255)
	fb.bar = (fb.bar + 16) % (fb.width - 16)
}

func scale(ih iup.Ihandle) (float64, float64) {
	_, w, h := iup.GetInt2(ih, "DRAWSIZE")
	return float64(w) / float64(fb.width), float64(h) / float64(fb.height)
}

func updateTile(cv iup.Ihandle) {
	tx := rand.Intn(fb.width/tile) * tile
	ty := rand.Intn(fb.height/tile) * tile
	fill(tx, ty, tile, tile, byte(rand.Intn(256)), byte(rand.Intn(256)), byte(rand.Intn(256)))

	sx, sy := scale(cv)
	x1, y1 := int(math.Floor(float64(tx)*sx)), int(math.Floor(float64(ty)*sy))
	x2, y2 := int(math.Ceil(float64(tx+tile)*sx)), int(math.Ceil(float64(ty+tile)*sy))
	cv.SetAttribute("UPDATERECT", fmt.Sprintf("%d %d %d %d", x1, y1, x2, y2))
}

func actionCb(ih iup.Ihandle) int {
	iup.DrawBegin(ih)
	defer iup.DrawEnd(ih)

	w, h := iup.DrawGetSize(ih)
	sx, sy := float64(w)/float64(fb.width), float64(h)/float64(fb.height)

	cx1, cy1, cx2, cy2 := 0, 0, w-1, h-1
	if _, err := fmt.Sscanf(ih.GetAttribute("CLIPRECT"), "%d %d %d %d", &cx1, &cy1, &cx2, &cy2); err != nil {
		cx1, cy1, cx2, cy2 = 0, 0, w-1, h-1
	}

	bx1 := max(0, int(math.Floor(float64(cx1)/sx)))
	by1 := max(0, int(math.Floor(float64(cy1)/sy)))
	bx2 := min(fb.width-1, int(math.Ceil(float64(cx2+1)/sx)))
	by2 := min(fb.height-1, int(math.Ceil(float64(cy2+1)/sy)))

	dx1, dy1 := int(math.Round(float64(bx1)*sx)), int(math.Round(float64(by1)*sy))
	dx2, dy2 := int(math.Round(float64(bx2+1)*sx)), int(math.Round(float64(by2+1)*sy))

	ih.SetAttribute("DRAWIMAGESRCRECT", fmt.Sprintf("%d %d %d %d", bx1, by1, bx2, by2))
	iup.DrawBitmap(ih, fb.data, fb.width, fb.height, fb.width*4, dx1, dy1, dx2-dx1, dy2-dy1)
	ih.SetAttribute("DRAWIMAGESRCRECT", nil)

	fb.frames++
	fb.pending = false
	return iup.DEFAULT
}
