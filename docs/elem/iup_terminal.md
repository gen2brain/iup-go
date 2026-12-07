## IupTerminal

Creates a terminal emulator control.
It inherits from [IupCanvas](../elem/iup_canvas.md).

The control implements a VT100/xterm compatible screen: UTF-8 text with wide and combining
characters (up to 4 combining marks per cell), ANSI colors (16, 256 and truecolor), text
attributes, scroll regions, alternate screen, scrollback history, images (Kitty graphics protocol, sixel and iTerm2 inline images) and keyboard input encoding. Applications feed output bytes through WRITE and receive encoded
user input through INPUT_CB. The terminal identifies itself as **xterm-256color**. Text is always UTF-8.

EXEC runs a command on a pseudo-terminal instead. The control then writes the command output
to the screen and sends user input to the command, after passing it to INPUT_CB when it is defined.

### Creation

    Ihandle* IupTerminal(void);

**Returns:** the identifier of the created element, or NULL if an error occurs.

### Attributes

**WRITE** (write-only) (non-inheritable): feeds bytes to the terminal. The value is processed
by the escape sequence parser and displayed. Cannot contain embedded NUL bytes; use WRITEDATA for arbitrary bytes.

**WRITEDATA** (write-only) (non-inheritable): same as WRITE, but feeds WRITEDATASIZE bytes from the given buffer, which may contain
any byte value. The buffer is not kept.

**WRITEDATASIZE** (non-inheritable): number of bytes used by WRITEDATA. Must be set before WRITEDATA.

**APPEND** (write-only) (non-inheritable): same as WRITE, appending "\r\n" after the value.

**COLUMNS** (read-only) (non-inheritable): current number of character columns.

**LINES** (read-only) (non-inheritable): current number of character lines.

**VISIBLECOLUMNS** (non-inheritable): number of columns used to compute the natural size.
Default: "80".

**VISIBLELINES** (non-inheritable): number of lines used to compute the natural size.
Default: "24".

**SCROLLBACKLINES** (non-inheritable): maximum number of history lines kept off screen.
Setting it discards the existing history. "0" disables scrollback. Default: "5000".

**CURSORSTYLE** (non-inheritable): cursor shape. Can be "BLOCK", "BAR" or "UNDERLINE".
Also changed by the DECSCUSR escape sequence. Default: "BLOCK".

**CURSORBLINK** (non-inheritable): cursor blinking. Can be YES or NO. Also changed by DEC private mode 12. Default: "NO".

**CURSORCOLOR** (non-inheritable): cursor color, in "R G B" format. When not defined, the cursor uses the text color
of the cell under it. Default: NULL.

**SCROLLONOUTPUT** (non-inheritable): scroll to the bottom when output arrives while the view is in the history. Can be YES or NO. Default: "YES".

**SCROLLONKEY** (non-inheritable): scroll to the bottom on key input while the view is in the history. Can be YES or NO. Default: "YES".

**OPTIONASMETA** [macOS Only] (non-inheritable): send Option as Meta, so Option+X produces ESC followed by X
instead of the character the keyboard layout composes. Can be YES or NO. Default: "NO".
In the other drivers, the key is reported as Alt. While YES, Option no longer composes accented characters or dead keys.

**BACKSPACEKEY** (non-inheritable): byte sent by the Backspace key. Can be "DEL" (0x7F) or "BS" (0x08).
Ctrl+Backspace sends the other one. Default: "DEL".

**DELETEKEY** (non-inheritable): what the Delete key sends. Can be "SEQUENCE" (ESC [ 3 ~) or "DEL" (0x7F).
Delete with modifiers always sends the sequence. Default: "SEQUENCE".

**ALTKEY** (non-inheritable): how Alt modifies a character. Can be "ESCAPE" (the character prefixed with ESC) or "8BIT"
(the character with bit 8 set, encoded in UTF-8). "8BIT" applies to ASCII characters only; other characters are prefixed with ESC.
Default: "ESCAPE".

**ALLOWOSC52** (non-inheritable): allow the OSC 52 escape sequence to set the system clipboard.
Can be YES or NO. Default: "NO". The clipboard read form, OSC 52 with "?", is not supported and is ignored.

**COLOR0** ... **COLOR15** (non-inheritable): the 16 base palette colors, in "R G B" format.
Defaults are the xterm palette. Also changed by the OSC 4 escape sequence.

**BOLDBRIGHT** (non-inheritable): bold text in one of the colors 0 to 7 (SGR 30 to 37) is drawn with the bright
color 8 to 15. Can be YES or NO. Default: "NO". Applies to text written after it is set.

**GRAPHICS** (non-inheritable): accepts images from the Kitty graphics protocol, sixel and iTerm2 inline images. Can be YES or NO. Default: "YES".
When NO, the image sequences are consumed and ignored, the device attributes report (DA1) and the iTerm2
capabilities report do not announce sixel, the Kitty queries get no answer, and the images already shown are removed.

**GRAPHICSMEMORY** (non-inheritable): memory available for decoded images, in megabytes, counted as 4 bytes per pixel. Default: "320".
When a new image does not fit, the oldest images without a placement are freed first, then the oldest placed images.
An image larger than the whole quota is refused.

[FGCOLOR](../attrib/iup_fgcolor.md): default text color. Default: "229 229 229".

[BGCOLOR](../attrib/iup_bgcolor.md): default background color. Default: "0 0 0".

[FONT](../attrib/iup_font.md): must be a monospaced font. Default: "Courier, 10".
When the configured font is not monospaced the control substitutes a monospaced family.
Changing it, or FONTFACE, FONTSIZE and FONTSTYLE, recomputes the number of columns and lines for the same control size and generates TERMSIZE_CB.
Bold and italic text is drawn with the corresponding style of the same font.
Box drawing characters (U+2500 to U+257F) and block elements (U+2580 to U+259F) are drawn by the control to fill the cell, not taken from the font.

**PADDING** (non-inheritable): margin between the border of the control and the text, in pixels, in the format
"widthxheight". Default: "2x2".

**PSCOLOR** (non-inheritable): background color of the selected text. When not defined, the selection is drawn
with the text and background colors swapped. Default: NULL.

**TEXTPSCOLOR** (non-inheritable): text color of the selected text. When not defined, the text keeps its color when
PSCOLOR is defined, and takes the background color when the colors are swapped. Default: NULL.

**LINEVALUEid** (read-only) (non-inheritable): text of a line, in UTF-8, without trailing blanks, or NULL when there is
no such line. "id" 0 to LINES-1 are the lines of the screen (of the alternate screen when it is active), whatever part
of the history the view shows; -1 is the newest line of the history and -HISTORYLINES the oldest. Each screen line is
returned on its own, a line wrapped by the terminal is not joined with the next one. The selection is not changed.

**HISTORYLINES** (read-only) (non-inheritable): number of lines currently in the history.

**SELECTEDTEXT** (read-only) (non-inheritable): the currently selected text, in UTF-8, or NULL when there is
no selection. Lines are separated by "\n"; a line wrapped by the terminal is joined without a separator.

**SELECTION** (write-only) (non-inheritable): "ALL" selects the whole buffer, including the history; "NONE" clears the selection;
"LASTOUTPUT" selects the output of the last command, when the shell reports its commands (see the Notes).

**AUTOCOPY** (non-inheritable): copy the selection to the clipboard when the mouse button is
released. Can be YES or NO. Default: "NO".

**CLIPBOARD** (write-only) (non-inheritable): clipboard operations. "COPY" copies the selection to the clipboard; "PASTE" sends the clipboard text to the application as if it were typed.

**INSERT** (write-only) (non-inheritable): sends the text to the application as if it were pasted.
When the application enabled bracketed paste, pasted and inserted text is wrapped in the paste markers, and its control
characters other than tab, line feed and carriage return are removed.

**INPUT** (write-only) (non-inheritable): sends the bytes to the application as if they were typed, without paste
markers. They go to INPUT_CB and then to the EXEC command, like typed keys.

**INPUTDATA** (write-only) (non-inheritable): same as INPUT, but sends INPUTDATASIZE bytes from the given buffer,
which may contain NUL bytes.

**INPUTDATASIZE** (non-inheritable): number of bytes used by INPUTDATA. Must be set before INPUTDATA.

**INPUTSOURCE** (read-only) (non-inheritable): inside INPUT_CB, what generated the bytes: "KEY" (a key typed by the
user), "PASTE" (a paste, CLIPBOARD=PASTE or INSERT), "INPUT" (INPUT or INPUTDATA), "MOUSE" (a mouse report, or a wheel
turned into cursor keys on the alternate screen), "FOCUS" (a focus report) or "REPLY" (the answer of the terminal to
a query from the application). NULL outside INPUT_CB.

**DETECTLINKS** (non-inheritable): detects URLs (http, https, ftp, file and mailto) in the text and
makes them links, like OSC 8 hyperlinks. Can be YES or NO. Default: "YES".

**FIND** (non-inheritable): searches for the given text, in UTF-8, in the screen and the history. The search
starts after the current selection in the FINDDIRECTION direction and wraps around. When found, the
text becomes the selection and is scrolled into view; when not found, the selection is cleared.
Lines wrapped by the terminal are searched as one line. The other occurrences on the screen are
highlighted with FINDHLCOLOR until FIND is set to NULL or an empty string. Returns the last text searched.

**FINDDIRECTION** (non-inheritable): direction of the find. Can be "UP" (towards the history) or
"DOWN". Default: "UP".

**FINDMATCHCASE** (non-inheritable): defines if the text comparison is case-sensitive when using
FIND. Can be YES or NO. Default: "NO".

**FINDCOUNT** (read-only) (non-inheritable): number of occurrences of the FIND text in the screen and the history.

**FINDHLCOLOR** (non-inheritable): background color of the highlighted FIND occurrences. The text is drawn
in black or white, whichever contrasts more. Default: "255 200 60".

**RESET** (write-only) (non-inheritable): fully resets the terminal and clears the history.

**CLEARSCREEN** (write-only) (non-inheritable): clears the visible screen.

**RESIZEDELAY** (non-inheritable): time in milliseconds the grid size must stay the same before the EXEC command
receives it and TERMSIZE_CB is called. The screen is reflowed at once. "0" reports every change at once.
Default: "100".

**TERMNAME** (non-inheritable): terminal type name, used as TERM for the EXEC command.
Default: "xterm-256color".

**EXEC** (write-only) (non-inheritable): starts a command on a pseudo-terminal and connects it to the terminal.
The value is the command line, split on spaces, with double quotes grouping an argument that contains spaces.
When NULL or empty it runs the SHELL environment variable, or "/bin/sh" ("/system/bin/sh" in Android, the COMSPEC environment variable in Windows). Setting it again terminates the previous command.
The command starts when the control is mapped, so it can be set before the dialog is shown.
On failure PTYERROR is set. Use KILL to terminate the command.
Not supported in iOS and WebAssembly.

**EXECDIR** (non-inheritable): directory where the EXEC command starts. When not defined, the command starts in the
current directory of the application. It is read when the command starts, so a change applies to the next EXEC.
When the directory cannot be used, the command is not started and PTYERROR is set.
Not supported in iOS and WebAssembly.

**SHELLINTEGRATION** (non-inheritable): when EXEC runs bash or zsh without arguments, the shell loads a script after
the user's own startup files that reports the prompts, the commands and the current directory (see the Notes).
Can be YES or NO. Default: "YES". Not supported in Windows.

**CURRENTDIR** (read-only) (non-inheritable): current directory reported by the shell (OSC 7 or the cwd of OSC 3008),
or NULL. It can be a directory on another computer, see CURRENTHOST.

**CURRENTHOST** (read-only) (non-inheritable): host name reported with CURRENTDIR, or NULL when the directory is on the
local computer.

**SCROLLTOPROMPT** (write-only) (non-inheritable): scrolls the history so the previous or the next prompt is at the
top. Can be "PREVIOUS" or "NEXT". Needs a shell that reports its prompts.

**KILL** (write-only) (non-inheritable): terminates the EXEC command.
"FORCE" kills it immediately, any other value requests a hang up.

**PTYPID** (read-only) (non-inheritable): process identifier of the EXEC command, or -1 when no command is running.

**PTYERROR** (read-only) (non-inheritable): description of the last EXEC failure, or NULL.

**AVAILABLE** (read-only) (non-inheritable): "YES" when the platform can run EXEC.
In Windows, it is "NO" before Windows 10 version 1809.

[EXPAND](../attrib/iup_expand.md): the default is "YES".

> 
>
> ------------------------------------------------------------------------

[ACTIVE](../attrib/iup_active.md), [SCREENPOSITION](../attrib/iup_screenposition.md), [POSITION](../attrib/iup_position.md), [MINSIZE](../attrib/iup_minsize.md), [MAXSIZE](../attrib/iup_maxsize.md), [WID](../attrib/iup_wid.md), [TIP](../attrib/iup_tip.md), [RASTERSIZE](../attrib/iup_rastersize.md), [ZORDER](../attrib/iup_zorder.md), [VISIBLE](../attrib/iup_visible.md), [THEME](../attrib/iup_theme.md): also accepted.

### Callbacks

**INPUT_CB**: action generated when the user types in the terminal or the terminal answers a query from the application.
The bytes are encoded in xterm keyboard format. INPUTSOURCE tells what generated them.

    int function(Ihandle *ih, char *bytes, int len);

**ih**: identifier of the element that activated the event.\
**bytes**: encoded input bytes. Not NUL terminated.\
**len**: number of bytes.

**Returns**: IUP_CLOSE will be processed. With EXEC, IUP_IGNORE drops the bytes, any other value sends them to the
command.

**OUTPUT_CB**: action generated when the EXEC command writes output, for each block of bytes read from the
pseudo-terminal, before it is displayed. Not generated for WRITE, WRITEDATA and APPEND.

    int function(Ihandle *ih, char *bytes, int len);

**ih**: identifier of the element that activated the event.\
**bytes**: output bytes, including escape sequences. Not NUL terminated.\
**len**: number of bytes.

In Windows, the console pseudo-terminal rewrites the output of the command and adds its own escape sequences.

**Returns**: IUP_CLOSE will be processed.

**TITLECHANGED_CB**: action generated when the application sets the window title (OSC 0 or OSC 2).

    int function(Ihandle *ih, char *title);

**ih**: identifier of the element that activated the event.\
**title**: the requested window title.

**Returns**: IUP_CLOSE will be processed.

**BELL_CB**: action generated by the BEL character. The control makes no sound and no visual bell.

    int function(Ihandle *ih);

**ih**: identifier of the element that activated the event.

**Returns**: IUP_CLOSE will be processed.

**TERMSIZE_CB**: action generated when the terminal grid is resized, after RESIZEDELAY. The first size is reported
at once.

    int function(Ihandle *ih, int columns, int lines);

**ih**: identifier of the element that activated the event.\
**columns**, **lines**: new size of the grid in cells.

**Returns**: IUP_CLOSE will be processed.

**EXECEXIT_CB**: action generated when the EXEC command terminates.

    int function(Ihandle *ih, int status);

**ih**: identifier of the element that activated the event.\
**status**: exit code of the command, or 128 plus the signal number when it was terminated by
a signal.

**Returns**: IUP_CLOSE will be processed.

**COMMANDEXIT_CB**: action generated when a command run from the shell prompt finishes, reported by the shell
with OSC 133.

    int function(Ihandle *ih, int status);

**ih**: identifier of the element that activated the event.\
**status**: exit status of the command.

**Returns**: IUP_CLOSE will be processed.

**DIRCHANGED_CB**: action generated when the current directory reported by the shell (OSC 7 or OSC 3008) changes,
or the same directory is reported by another host. CURRENTHOST is already updated.

    int function(Ihandle *ih, const char *path);

**ih**: identifier of the element that activated the event.\
**path**: the new current directory.

**Returns**: IUP_CLOSE will be processed.

**RIGHTCLICK_CB**: Action generated when the right mouse button is pressed over the terminal.
Not generated while the application uses mouse reporting, unless Shift is pressed.

    int function(Ihandle *ih, int lin, int col);

**ih**: identifier of the element that activated the event.\
**lin**, **col**: cell under the mouse, in the visible area, starting at 1.

**Returns**: IUP_CLOSE will be processed.

**LINK_CB**: Action generated when a link is clicked with Ctrl pressed (Cmd in macOS). When the
application uses mouse reporting, Shift must also be pressed.

    int function(Ihandle *ih, const char *url);

**ih**: identifier of the element that activated the event.\
**url**: the link URI.

**Returns**: IUP_DEFAULT opens the URL with [IupHelp](../func/iup_help.md), which is also what
happens when the callback is not defined. IUP_IGNORE leaves the URL alone. IUP_CLOSE will be processed.

> 
>
> ------------------------------------------------------------------------

[MAP_CB](../call/iup_map_cb.md), [UNMAP_CB](../call/iup_unmap_cb.md), [DESTROY_CB](../call/iup_destroy_cb.md), [GETFOCUS_CB](../call/iup_getfocus_cb.md), [KILLFOCUS_CB](../call/iup_killfocus_cb.md), [ENTERWINDOW_CB](../call/iup_enterwindow_cb.md), [LEAVEWINDOW_CB](../call/iup_leavewindow_cb.md): common callbacks are supported.

### Notes

Supported escape sequences: cursor movement (CUU, CUD, CUF, CUB, CNL, CPL, CHA, CUP, HPA,
VPA, HPR, VPR), erase (ED, EL, ECH), editing (ICH, DCH, IL, DL, REP), scrolling (SU, SD,
DECSTBM), tabs (HTS, TBC, CHT, CBT), SGR text attributes with 16/256/truecolor, underline styles
(SGR 4:1 to 4:5, 21) and underline color (SGR 58, 59), save/restore
cursor (DECSC, DECRC, SCOSC, SCORC), DEC private modes 1, 6, 7, 12, 25, 47, 66, 80, 1047, 1048, 1049,
1000, 1002, 1003, 1004, 1006, 1070, 2004, 2026, 2027, 8452, cursor style (DECSCUSR), DEC Special Graphics charset, OSC 0/2 title,
OSC 4 palette, OSC 7 current directory, OSC 8 hyperlinks, OSC 10/11 default colors, OSC 52 clipboard (see ALLOWOSC52), OSC 104 palette reset, OSC 133 prompt marks,
and the reports DSR, CPR, DA1, DA2, XTVERSION, DECRQM, XTSMGRAPHICS, XTWINOPS 14, 16 and 18, and the iTerm2
ReportCellSize and Capabilities (OSC 1337). Unknown sequences are consumed and ignored.

While the application holds synchronized output (mode 2026) the screen is not redrawn, for at most one second.

Text with the blink attribute (SGR 5) is not drawn blinking.

Characters are grouped into grapheme clusters (Unicode 17), so emoji sequences joined with ZWJ, emoji with a
skin tone, flags and Hangul syllables occupy a single cell or a single double-width cell. A cluster takes
the width of its first character; the emoji variation selector U+FE0F makes it double-width and U+FE0E
single-width, and a flag is double-width. Clustering is DEC private mode 2027, set by default; resetting
it places each character in its own cell, with combining marks joined to the previous one.

Tab is consumed by the terminal and sent to the application; it does not move the focus to the next control.

The terminal encodes and sends every key it receives in K_ANY. To use a key as an application shortcut, set its
[K_* callback](../call/iup_k_any.md) on the terminal, for example K_cM for Ctrl+M: it is called instead of K_ANY, so the
key is not sent to the application running in the terminal.
Keys combined with Sys (Command in macOS, the Windows or Super key in the other systems) are not sent to the application.

With Num Lock off, the numeric keypad navigation keys send the same sequences as the main navigation keys.
With Num Lock on, its digits and operators send their characters and Enter sends CR, unless the application
selected the keypad application mode (DECKPAM, ESC =, or DEC private mode 66), where they send ESC O followed by a letter,
as a VT100. ESC > (DECKPNM) restores the numeric mode.

The scrollbar and the mouse wheel navigate the history. The view snaps to the bottom on new output
or key input (see SCROLLONOUTPUT and SCROLLONKEY). The alternate screen has no history, so there the wheel is translated to cursor keys.

Selection: drag with the left button selects characters, a double click selects a word, a second
double click on the same word selects the line, and Shift with the left button extends the current
selection. The middle button pastes. Ctrl+Shift+C or Sys+C (Command+C in macOS) copies, and Ctrl+Shift+V or Sys+V (Command+V in macOS) pastes.

Holding Ctrl (Cmd in macOS) over a link underlines it.

When the application enables mouse reporting the mouse belongs to the application and the terminal stops selecting. Hold Shift to select anyway.

The EXEC command is terminated when the control is destroyed. Resizing the control resizes the pseudo-terminal and the command receives SIGWINCH.

Shell integration: a shell that marks its prompts and commands with OSC 133 and reports its directory with OSC 7
enables SCROLLTOPROMPT, SELECTION=LASTOUTPUT, COMMANDEXIT_CB, CURRENTDIR and DIRCHANGED_CB. For bash and zsh started
by EXEC the terminal adds this itself (see SHELLINTEGRATION); in bash, COMMANDEXIT_CB and LASTOUTPUT need bash 4.4 or
later. Other shells that already emit these sequences work as well. The directory is also taken from the cwd field of
the systemd context sequence (OSC 3008).

When the terminal is resized, lines wrapped by the terminal are wrapped again at the new width, the history included, and the cursor keeps its place in the text.
A taller terminal brings lines back from the history. The alternate screen is not reflowed.
When the shell marks its prompts with OSC 133 and is waiting at the prompt, the prompt is not reflowed: its rows are cleared
and keep their number.
The prompt mark can carry the redraw option of kitty: "redraw=0" (the shell does not redraw, the prompt is reflowed),
"redraw=last" (only the last line of the prompt is cleared, as bash redraws) or "redraw=1", the default (the whole prompt is cleared).
A shell context of the systemd context sequence (OSC 3008 with type=shell) is a prompt mark with "redraw=last", and a
command context (type=command) marks the start of the command output.

Images: the terminal shows images sent with the Kitty graphics protocol, sixel and the iTerm2 inline images
protocol (see GRAPHICS). Images are anchored to the text: they scroll with it into the history, follow it when the terminal is resized,
and belong to the screen they were drawn on, so leaving the alternate screen removes its images. Erasing the whole
screen (ED 2) removes the images that intersect it, clearing the history (ED 3) removes the images anchored in the
history, and RESET removes all images. An image keeps its size in cells when the font changes and is scaled with the
text. When lines scroll inside a scroll region with margins, the image rows pushed past the margins are cut, except
the rows that go to the history. Images are limited to 10000x10000 pixels: a larger Kitty or iTerm2 image is refused,
a larger sixel image is cut, and the display size of an iTerm2 image is reduced to fit.

Kitty graphics protocol: transmission of 24 and 32-bit pixels and PNG, directly (t=d, in chunks) or from a file (t=f),
or from a temporary file that is deleted after reading (t=t); placement, the query (a=q), the delete forms except
animation frames, and the z-index layers, under the cell backgrounds, under the text and over the text. The path is
resolved first: a file must be a regular file outside /proc, /sys and /dev, and a temporary file must be in a
temporary directory (TMPDIR, TEMP, TMP, /tmp or /dev/shm) and have "tty-graphics-protocol" in its name. Compressed
data (o=z), shared memory (t=s), animation, relative placements and Unicode placeholders are not supported and get
an error answer, so the program can fall back to other forms. PNG is decoded by
[IupImageFromBuffer](../func/iup_imagefrombuffer.md), so it is not available in Motif.

Sixel: the image is drawn at the cursor, scrolling the screen when needed, and the cursor ends on the last text
row of the image, at its first column, as in xterm, or at its right with DEC private mode 8452. Text written or
erased over an image clears the image under those cells only. Mode 80 (sixel display mode) draws the image at the
top left corner without moving the cursor, and mode 1070, set by default, gives each image its own color registers.
The terminal reports 256 color registers. P2=1 leaves the unpainted pixels transparent.

iTerm2 inline images: OSC 1337 File with inline=1, and the multipart form MultipartFile, FilePart and FileEnd.
The width and height arguments accept cells, pixels (px), a percentage of the terminal (%) or auto, with
preserveAspectRatio. The file is decoded by [IupImageFromBuffer](../func/iup_imagefrombuffer.md) after its size is
read from the header, so PNG, JPEG, GIF, BMP, WebP and TIFF are accepted when the driver decodes them; other files
are ignored. A file without inline=1 is a download in iTerm2 and is ignored. The image is drawn at the cursor, and the cursor ends on its last
row, at its right. As with sixel, text written or erased over the image clears the image under those cells only.
For EXEC, the terminal does not set TERM_PROGRAM or LC_TERMINAL and passes on the values it inherits, so programs
that look for those variables must be told to use the protocol, for example "chafa -f iterm" or "timg -pi". Programs
can also ask with the iTerm2 Capabilities report; its code F stands for both focus reporting and files in that
specification.

The size of the text area and of a cell are reported by XTWINOPS 14 and 16, the cell size by the iTerm2
ReportCellSize with a scale of 1, and, for EXEC on Linux, BSD and macOS, in the pseudo-terminal window size. They are in the drawing units of the control, so on a display with a scale
factor the images are scaled up with the text. In Windows, the system console (ConPTY) does not pass image sequences from the EXEC
command, so there images are only shown when written with WRITE or WRITEDATA.

### Examples

[Browse for Example Files](../../examples/)

![](../images/iupterminal.png)

    Ihandle* term = IupTerminal();
    IupSetAttribute(term, "WRITE", "\033[1;32mhello\033[0m world\r\n");

Running a shell:

    Ihandle* term = IupTerminal();
    IupSetAttribute(term, "EXEC", "/bin/bash -l");
