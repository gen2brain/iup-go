/** \file
 * \brief Text Control (iOS UIKit)
 *
 * See Copyright Notice in "iup.h"
 */

#import <UIKit/UIKit.h>
#import <CoreText/CoreText.h>
#import <objc/runtime.h>

#include <string.h>
#include <stdio.h>
#include <math.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_globalattrib.h"
#include "iup_str.h"
#include "iup_mask.h"
#include "iup_focus.h"
#include "iup_image.h"
#include "iup_array.h"
#include "iup_text.h"
#include "iup_key.h"

#include "iupcocoatouch_drv.h"


static const void* IUPCOCOATOUCH_TEXT_DELEGATE_KEY = "IUPCOCOATOUCH_TEXT_DELEGATE";
static const void* IUPCOCOATOUCH_LAYOUT_DELEGATE_KEY = "IUPCOCOATOUCH_LAYOUT_DELEGATE";

@interface IupCocoaTouchTextField : UITextField
@property(nonatomic, assign) Ihandle* ihandle;
@end

static BOOL cocoaTouchTextIsReturnPress(UIPress* press)
{
	UIKeyboardHIDUsage hid = [[press key] keyCode];
	return hid == UIKeyboardHIDUsageKeyboardReturnOrEnter || hid == UIKeyboardHIDUsageKeypadEnter;
}

@implementation IupCocoaTouchTextField

- (instancetype)initWithFrame:(CGRect)frame
{
	self = [super initWithFrame:frame];
	if (self)
	{
		self.autocapitalizationType = UITextAutocapitalizationTypeNone;
		self.autocorrectionType = UITextAutocorrectionTypeNo;
		self.smartQuotesType = UITextSmartQuotesTypeNo;
		self.smartDashesType = UITextSmartDashesTypeNo;
	}
	return self;
}

- (NSArray<UIKeyCommand*>*)keyCommands
{
	return iupCocoaTouchKeyCommands();
}

- (BOOL)canPerformAction:(SEL)action withSender:(id)sender
{
	if (action == @selector(iupCocoaTouchKeyCommand:))
		return iupCocoaTouchKeyCommandAllowed(self);
	return [super canPerformAction:action withSender:sender];
}

- (void)iupCocoaTouchKeyCommand:(UIKeyCommand*)command
{
	iupCocoaTouchKeyCommandEvent(_ihandle, command, self);
}

/* a hardware Return already went through K_ANY here; UIKit would repeat it in textFieldShouldReturn */
- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event
{
	BOOL handled = NO;
	for (UIPress* p in presses)
		if (iupCocoaTouchKeyEvent(_ihandle, p, true) || cocoaTouchTextIsReturnPress(p)) handled = YES;
	if (!handled) [super pressesBegan:presses withEvent:event];
}

- (void)pressesEnded:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event
{
	BOOL handled = NO;
	for (UIPress* p in presses)
		if (iupCocoaTouchKeyEvent(_ihandle, p, false) || cocoaTouchTextIsReturnPress(p)) handled = YES;
	if (!handled) [super pressesEnded:presses withEvent:event];
}

/* an empty field changes no text, so the delegate never sees this Backspace */
- (void)deleteBackward
{
	if ([self.text length] == 0 && iupCocoaTouchKeyText(_ihandle, self, K_BS)) return;
	[super deleteBackward];
}

@end


static NSString* const IUPCOCOATOUCH_DOUBLE_UNDERLINE = @"IupCocoaTouchDoubleUnderline";

/* TextKit 2 draws the first line of NSUnderlineStyleDouble on the baseline */
API_AVAILABLE(ios(15.0))
@interface IupCocoaTouchTextLayoutFragment : NSTextLayoutFragment
@end

@implementation IupCocoaTouchTextLayoutFragment

- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context
{
	[super drawAtPoint:point inContext:context];
	for (NSTextLineFragment* line in self.textLineFragments)
	{
		NSAttributedString* s = line.attributedString;
		[s enumerateAttribute:IUPCOCOATOUCH_DOUBLE_UNDERLINE inRange:line.characterRange options:0
			usingBlock:^(id value, NSRange r, BOOL* stop) {
				(void)stop;
				if (![value boolValue]) return;
				NSUInteger end = NSMaxRange(r);
				while (end > r.location && [[s string] characterAtIndex:end - 1] == '\n') end--;
				if (end <= r.location) return;
				UIFont* font = [s attribute:NSFontAttributeName atIndex:r.location effectiveRange:NULL];
				UIColor* color = [s attribute:NSForegroundColorAttributeName atIndex:r.location effectiveRange:NULL];
				if (!font) font = [UIFont systemFontOfSize:[UIFont systemFontSize]];
				if (!color) color = [UIColor labelColor];
				CGFloat thick = MAX(1.0, CTFontGetUnderlineThickness((CTFontRef)font));
				CGFloat x = point.x + line.typographicBounds.origin.x;
				CGFloat x1 = x + [line locationForCharacterAtIndex:(NSInteger)r.location].x;
				CGFloat x2 = x + [line locationForCharacterAtIndex:(NSInteger)end].x;
				CGFloat y = point.y + line.typographicBounds.origin.y + line.glyphOrigin.y - CTFontGetUnderlinePosition((CTFontRef)font);
				CGContextSaveGState(context);
				CGContextSetFillColorWithColor(context, color.CGColor);
				CGContextFillRect(context, CGRectMake(x1, y, x2 - x1, thick));
				CGContextFillRect(context, CGRectMake(x1, y + 2 * thick, x2 - x1, thick));
				CGContextRestoreGState(context);
			}];
	}
}

@end

/* creates the fragments and passes every other call on to the delegate UIKit installed */
API_AVAILABLE(ios(15.0))
@interface IupCocoaTouchTextLayoutDelegate : NSObject <NSTextLayoutManagerDelegate>
{
	id<NSTextLayoutManagerDelegate> _inner;
}
- (instancetype)initWithInner:(id<NSTextLayoutManagerDelegate>)inner;
@end

@implementation IupCocoaTouchTextLayoutDelegate

- (instancetype)initWithInner:(id<NSTextLayoutManagerDelegate>)inner
{
	self = [super init];
	if (self) _inner = inner;
	return self;
}

- (NSTextLayoutFragment*)textLayoutManager:(NSTextLayoutManager*)textLayoutManager textLayoutFragmentForLocation:(id<NSTextLocation>)location inTextElement:(NSTextElement*)textElement
{
	(void)textLayoutManager; (void)location;
	return [[[IupCocoaTouchTextLayoutFragment alloc] initWithTextElement:textElement range:textElement.elementRange] autorelease];
}

- (BOOL)respondsToSelector:(SEL)selector
{
	return [super respondsToSelector:selector] || [_inner respondsToSelector:selector];
}

- (id)forwardingTargetForSelector:(SEL)selector
{
	return [_inner respondsToSelector:selector] ? _inner : nil;
}

@end

@interface IupCocoaTouchTextView : UITextView
@property(nonatomic, assign) Ihandle* ihandle;
@property(nonatomic, assign) BOOL unwrapped;
@property(nonatomic, assign) CGFloat contentWidth;
@property(nonatomic, retain) UIColor* defaultColor;
@end

@implementation IupCocoaTouchTextView

- (instancetype)initWithFrame:(CGRect)frame
{
	self = [super initWithFrame:frame];
	if (!self)
		return nil;
	if (@available(iOS 16.0, *))
	{
		IupCocoaTouchTextLayoutDelegate* d = [[IupCocoaTouchTextLayoutDelegate alloc] initWithInner:self.textLayoutManager.delegate];
		self.textLayoutManager.delegate = d;
		objc_setAssociatedObject(self, IUPCOCOATOUCH_LAYOUT_DELEGATE_KEY, d, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
		[d release];
	}
	self.autocapitalizationType = UITextAutocapitalizationTypeNone;
	self.autocorrectionType = UITextAutocorrectionTypeNo;
	self.smartQuotesType = UITextSmartQuotesTypeNo;
	self.smartDashesType = UITextSmartDashesTypeNo;
	_contentWidth = -1;
	_defaultColor = [[UIColor labelColor] retain];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(textStorageEdited:)
	                                             name:NSTextStorageDidProcessEditingNotification object:self.textStorage];
	return self;
}

- (void)dealloc
{
	[[NSNotificationCenter defaultCenter] removeObserver:self];
	[_defaultColor release];
	[super dealloc];
}

- (void)textStorageEdited:(NSNotification*)note
{
	(void)note;
	_contentWidth = -1;
	if (_unwrapped)
	{
		[self setNeedsLayout];
		[self.superview setNeedsLayout];
	}
}

- (CGFloat)unwrappedWidth
{
	if (_contentWidth < 0)
	{
		CGRect r = [self.textStorage boundingRectWithSize:CGSizeMake(CGFLOAT_MAX, CGFLOAT_MAX)
		                                          options:NSStringDrawingUsesLineFragmentOrigin context:nil];
		_contentWidth = ceil(r.size.width) + 2 * self.textContainer.lineFragmentPadding;
	}
	return _contentWidth + self.textContainerInset.left + self.textContainerInset.right;
}

- (NSArray<UIKeyCommand*>*)keyCommands
{
	return iupCocoaTouchKeyCommands();
}

- (BOOL)canPerformAction:(SEL)action withSender:(id)sender
{
	if (action == @selector(iupCocoaTouchKeyCommand:))
		return iupCocoaTouchKeyCommandAllowed(self);
	return [super canPerformAction:action withSender:sender];
}

- (void)iupCocoaTouchKeyCommand:(UIKeyCommand*)command
{
	iupCocoaTouchKeyCommandEvent(_ihandle, command, self);
}

/* UITextView puts width tracking back on every time it lays out, which re-wraps a WORDWRAP=NO text */
- (void)layoutSubviews
{
	[super layoutSubviews];
	if (!_unwrapped) return;
	NSTextContainer* tc = self.textContainer;
	UIEdgeInsets inset = self.textContainerInset;
	CGFloat width = MAX(self.bounds.size.width, [self unwrappedWidth]) - inset.left - inset.right;
	if (tc.widthTracksTextView || tc.size.width != width)
	{
		tc.widthTracksTextView = NO;
		tc.size = CGSizeMake(width, CGFLOAT_MAX);
	}
}

- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event
{
	BOOL handled = NO;
	for (UIPress* p in presses)
		if (iupCocoaTouchKeyEvent(_ihandle, p, true)) handled = YES;
	if (!handled) [super pressesBegan:presses withEvent:event];
}

- (void)pressesEnded:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event
{
	BOOL handled = NO;
	for (UIPress* p in presses)
		if (iupCocoaTouchKeyEvent(_ihandle, p, false)) handled = YES;
	if (!handled) [super pressesEnded:presses withEvent:event];
}

/* an empty field changes no text, so the delegate never sees this Backspace */
- (void)deleteBackward
{
	if ([self.text length] == 0 && iupCocoaTouchKeyText(_ihandle, self, K_BS)) return;
	[super deleteBackward];
}

@end


@implementation IupCocoaTouchTextScroll

- (instancetype)initWithTextView:(IupCocoaTouchTextView*)tv
{
	self = [super initWithFrame:CGRectZero];
	if (self)
	{
		self.textView = tv;
		self.showsVerticalScrollIndicator = NO;
		[self addSubview:tv];
	}
	return self;
}

- (void)dealloc
{
	[_textView release];
	[super dealloc];
}

- (void)layoutSubviews
{
	[super layoutSubviews];
	CGSize size = self.bounds.size;
	CGFloat width = MAX(size.width, [(IupCocoaTouchTextView*)_textView unwrappedWidth]);
	if (_textView.frame.size.width != width || _textView.frame.size.height != size.height)
		_textView.frame = CGRectMake(0, 0, width, size.height);
	if (self.contentSize.width != width || self.contentSize.height != size.height)
		self.contentSize = CGSizeMake(width, size.height);
}

- (void)revealRange:(NSRange)range
{
	[self layoutIfNeeded];
	[_textView layoutIfNeeded];
	UITextPosition* pos = [_textView positionFromPosition:_textView.beginningOfDocument offset:(NSInteger)NSMaxRange(range)];
	if (!pos) return;
	CGRect caret = [_textView convertRect:[_textView caretRectForPosition:pos] toView:self];
	caret.origin.y = self.contentOffset.y;
	caret.size.height = 1;
	[self scrollRectToVisible:caret animated:NO];
}

- (BOOL)canBecomeFirstResponder
{
	return [_textView canBecomeFirstResponder];
}

- (BOOL)becomeFirstResponder
{
	return [_textView becomeFirstResponder];
}

- (BOOL)resignFirstResponder
{
	return [_textView resignFirstResponder];
}

- (BOOL)isFirstResponder
{
	return [_textView isFirstResponder];
}

@end


@interface IupCocoaTouchSpinView : UIView
@property(nonatomic, assign) Ihandle* ihandle;
@property(nonatomic, retain) UITextField* field;
@property(nonatomic, retain) UIStepper* stepper;
@end

#define IUPCOCOATOUCH_SPIN_GAP 4

static CGFloat cocoaTouchSpinStepperWidth(UIStepper* stepper);

@implementation IupCocoaTouchSpinView

- (BOOL)canBecomeFirstResponder
{
	return _field ? [_field canBecomeFirstResponder] : NO;
}

- (BOOL)becomeFirstResponder
{
	return _field ? [_field becomeFirstResponder] : NO;
}

- (BOOL)isFirstResponder
{
	return _field ? [_field isFirstResponder] : NO;
}

- (instancetype)initWithFrame:(CGRect)frame ihandle:(Ihandle*)ih
{
	self = [super initWithFrame:frame];
	if (self)
	{
		_ihandle = ih;
		IupCocoaTouchTextField* f = [[IupCocoaTouchTextField alloc] initWithFrame:CGRectZero];
		f.ihandle = ih;
		f.borderStyle = UITextBorderStyleRoundedRect;
		f.keyboardType = UIKeyboardTypeNumbersAndPunctuation;
		_field = f;
		[self addSubview:f];

		_stepper = [[UIStepper alloc] initWithFrame:CGRectZero];
		[self addSubview:_stepper];
	}
	return self;
}

- (void)dealloc
{
	[_field release];
	[_stepper release];
	[super dealloc];
}

- (void)layoutSubviews
{
	[super layoutSubviews];
	CGFloat w = self.bounds.size.width;
	CGFloat h = self.bounds.size.height;
	CGSize stepper_size = [_stepper intrinsicContentSize];
	CGFloat stepper_w = cocoaTouchSpinStepperWidth(_stepper);
	CGFloat gap = IUPCOCOATOUCH_SPIN_GAP;
	CGFloat field_w = w - stepper_w - gap;
	if (field_w < 0) field_w = 0;
	_field.frame = CGRectMake(0, 0, field_w, h);
	_stepper.frame = CGRectMake(field_w + gap, (h - stepper_size.height)/2, stepper_w, stepper_size.height);
}

@end


@interface IupCocoaTouchTextDelegate : NSObject <UITextFieldDelegate, UITextViewDelegate, UIGestureRecognizerDelegate>
@property(nonatomic, assign) Ihandle* ihandle;
@end


static IupCocoaTouchSpinView* cocoaTouchTextSpin(Ihandle* ih)
{
	if (!ih) return nil;
	id h = ih->handle;
	return [h isKindOfClass:[IupCocoaTouchSpinView class]] ? (IupCocoaTouchSpinView*)h : nil;
}

static UITextField* cocoaTouchTextField(Ihandle* ih)
{
	if (!ih) return nil;
	id h = ih->handle;
	if ([h isKindOfClass:[UITextField class]]) return (UITextField*)h;
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	return spin ? spin.field : nil;
}

static UITextView* cocoaTouchTextView(Ihandle* ih)
{
	if (!ih) return nil;
	id h = ih->handle;
	if ([h isKindOfClass:[IupCocoaTouchTextScroll class]]) return [(IupCocoaTouchTextScroll*)h textView];
	return [h isKindOfClass:[UITextView class]] ? (UITextView*)h : nil;
}

static void cocoaTouchTextScrollLineToVisible(UITextView* v, NSUInteger index)
{
	[v layoutIfNeeded];

	UITextPosition* pos = [v positionFromPosition:v.beginningOfDocument offset:(NSInteger)MIN(index, v.textStorage.length)];
	if (!pos) return;
	CGRect line = [v caretRectForPosition:pos];

	UIEdgeInsets inset = v.textContainerInset;
	CGFloat view_h = v.bounds.size.height;
	CGFloat top = line.origin.y - inset.top, bottom = CGRectGetMaxY(line) + inset.bottom;
	CGFloat y = v.contentOffset.y;
	if (top < y)
		y = top;
	else if (bottom > y + view_h)
		y = bottom - view_h;
	y = MAX(0, MIN(y, v.contentSize.height - view_h));
	[v setContentOffset:CGPointMake(v.contentOffset.x, y) animated:NO];
}

static void cocoaTouchTextScrollRangeToVisible(UITextView* v, NSRange range)
{
	if (v.scrollEnabled)
		cocoaTouchTextScrollLineToVisible(v, range.location);
	else
		[v scrollRangeToVisible:range];
	if ([v.superview isKindOfClass:[IupCocoaTouchTextScroll class]])
		[(IupCocoaTouchTextScroll*)v.superview revealRange:range];
}

static UIView* cocoaTouchTextEditor(Ihandle* ih)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (f) return f;
	return cocoaTouchTextView(ih);
}

static NSString* cocoaTouchTextGetString(Ihandle* ih)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (f) return [f text] ? [f text] : @"";
	UITextView* v = cocoaTouchTextView(ih);
	if (v) return v.textStorage.string;
	return @"";
}

static void cocoaTouchTextSetString(Ihandle* ih, NSString* value)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (f) { [f setText:value]; return; }
	UITextView* v = cocoaTouchTextView(ih);
	if (v) [v setText:value];
}

static NSRange cocoaTouchTextFieldSelection(UITextField* f)
{
	UITextRange* r = f.selectedTextRange;
	if (!r) return NSMakeRange(0, 0);
	NSInteger s = [f offsetFromPosition:f.beginningOfDocument toPosition:r.start];
	NSInteger e = [f offsetFromPosition:f.beginningOfDocument toPosition:r.end];
	if (s < 0) s = 0;
	if (e < s) e = s;
	return NSMakeRange((NSUInteger)s, (NSUInteger)(e - s));
}

static void cocoaTouchTextFieldSetSelection(UITextField* f, NSUInteger start, NSUInteger end)
{
	NSUInteger len = [[f text] length];
	if (start > len) start = len;
	if (end   > len) end   = len;
	if (end < start) end = start;
	UITextPosition* s = [f positionFromPosition:f.beginningOfDocument offset:(NSInteger)start];
	UITextPosition* e = [f positionFromPosition:f.beginningOfDocument offset:(NSInteger)end];
	if (s && e) f.selectedTextRange = [f textRangeFromPosition:s toPosition:e];
}

static NSRange cocoaTouchTextSelection(Ihandle* ih)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (f) return cocoaTouchTextFieldSelection(f);
	UITextView* v = cocoaTouchTextView(ih);
	if (v) return [v selectedRange];
	return NSMakeRange(0, 0);
}

static void cocoaTouchTextSetSelection(Ihandle* ih, NSUInteger start, NSUInteger end)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (f) { cocoaTouchTextFieldSetSelection(f, start, end); return; }
	UITextView* v = cocoaTouchTextView(ih);
	if (!v) return;
	NSUInteger len = [[v text] length];
	if (start > len) start = len;
	if (end   > len) end   = len;
	if (end < start) end = start;
	[v setSelectedRange:NSMakeRange(start, end - start)];
}

static void cocoaTouchTextCharSelection(Ihandle* ih, int* start, int* end)
{
	NSRange r = cocoaTouchTextSelection(ih);
	NSString* s = cocoaTouchTextGetString(ih);
	*start = iupCocoaTouchStrUnitToChar(s, r.location);
	*end = iupCocoaTouchStrUnitToChar(s, r.location + r.length);
}

static void cocoaTouchTextSetCharSelection(Ihandle* ih, int start, int end)
{
	NSString* s = cocoaTouchTextGetString(ih);
	cocoaTouchTextSetSelection(ih, iupCocoaTouchStrCharToUnit(s, start), iupCocoaTouchStrCharToUnit(s, end));
}

#define COCOATOUCH_TEXT_CHUNK 4096

/* unit index where line lin starts, the length when there is no such line */
static NSUInteger cocoaTouchTextLineStart(NSString* s, int lin)
{
	NSUInteger len = s.length, from = 0;
	unichar buf[COCOATOUCH_TEXT_CHUNK];
	int cur = 1;
	if (lin <= 1) return 0;
	while (from < len)
	{
		NSUInteger n = MIN(len - from, (NSUInteger)COCOATOUCH_TEXT_CHUNK), i;
		[s getCharacters:buf range:NSMakeRange(from, n)];
		for (i = 0; i < n; i++)
			if (buf[i] == '\n' && ++cur == lin) return from + i + 1;
		from += n;
	}
	return len;
}

/* newlines in [0, to); *line_start is set after the last one */
static int cocoaTouchTextCountLines(NSString* s, NSUInteger to, NSUInteger* line_start)
{
	NSUInteger from = 0;
	unichar buf[COCOATOUCH_TEXT_CHUNK];
	int count = 0;
	*line_start = 0;
	if (to > s.length) to = s.length;
	while (from < to)
	{
		NSUInteger n = MIN(to - from, (NSUInteger)COCOATOUCH_TEXT_CHUNK), i;
		[s getCharacters:buf range:NSMakeRange(from, n)];
		for (i = 0; i < n; i++)
			if (buf[i] == '\n') { count++; *line_start = from + i + 1; }
		from += n;
	}
	return count;
}

IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos)
{
	if (!pos) return;
	*pos = 0;
	NSString* s = cocoaTouchTextGetString(ih);
	if (!s) return;

	if (lin < 1) lin = 1;
	if (col < 1) col = 1;
	NSUInteger len = s.length, start = cocoaTouchTextLineStart(s, lin), i = start;
	int n = (int)iupCocoaTouchStrCountChars(s, 0, start), c = 1;
	while (i < len && c < col)
	{
		unichar ch = [s characterAtIndex:i];
		if (ch == '\n') break;
		i += (i + 1 < len && CFStringIsSurrogateHighCharacter(ch)) ? 2 : 1;
		c++;
		n++;
	}
	*pos = n;
}

IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col)
{
	if (lin) *lin = 1;
	if (col) *col = 1;
	NSString* s = cocoaTouchTextGetString(ih);
	if (!s || pos <= 0) return;
	NSUInteger end = iupCocoaTouchStrCharToUnit(s, pos), line_start;
	int l = cocoaTouchTextCountLines(s, end, &line_start) + 1;
	if (lin) *lin = l;
	if (col) *col = (int)iupCocoaTouchStrCountChars(s, line_start, end) + 1;
}

IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h)
{
	(void)ih;
	if (w) *w += 16;
	if (h) *h += 12;
}

static CGFloat cocoaTouchSpinStepperWidth(UIStepper* stepper)
{
	CGFloat width = [stepper intrinsicContentSize].width;
	return width > 0 ? width : 94.0;
}

IUP_SDK_API void iupdrvTextAddSpin(Ihandle* ih, int* w, int h)
{
	static int stepper_w = 0;
	(void)h;
	if (!ih || !iupAttribGetBoolean(ih, "SPIN")) return;
	if (!stepper_w)
	{
		UIStepper* stepper = [[UIStepper alloc] initWithFrame:CGRectZero];
		stepper_w = (int)ceil(cocoaTouchSpinStepperWidth(stepper)) + IUPCOCOATOUCH_SPIN_GAP;
		[stepper release];
	}
	if (w) *w += stepper_w;
}

IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* x, int* y)
{
	static int field_chrome_w = -1, view_chrome_w = -1;

	if (field_chrome_w < 0)
	{
		UITextField* f = [[UITextField alloc] initWithFrame:CGRectMake(0, 0, 200, 40)];
		f.borderStyle = UITextBorderStyleRoundedRect;
		field_chrome_w = 200 - (int)floor([f textRectForBounds:f.bounds].size.width);
		[f release];

		UITextView* tv = [[UITextView alloc] initWithFrame:CGRectMake(0, 0, 200, 40)];
		tv.textContainerInset = UIEdgeInsetsZero;
		view_chrome_w = (int)ceil(tv.textContainerInset.left + tv.textContainerInset.right + 2 * tv.textContainer.lineFragmentPadding);
		[tv release];
	}

	if (x) *x += (ih->data->is_multiline ? view_chrome_w : field_chrome_w) + 2;
	if (y) *y += 2;
}

/* bulk begin/end builds up a mutable attributed string; commit once on end */
IUP_SDK_API void* iupdrvTextAddFormatTagStartBulk(Ihandle* ih)
{
	UITextView* tv = cocoaTouchTextView(ih);
	if (!tv) return NULL;
	NSMutableAttributedString* bulk = [[NSMutableAttributedString alloc] initWithAttributedString:tv.attributedText];
	iupAttribSet(ih, "_IUPCOCOATOUCH_BULK_ATTR", (char*)bulk);
	return bulk;
}

IUP_SDK_API void iupdrvTextAddFormatTagStopBulk(Ihandle* ih, void* state)
{
	UITextView* tv = cocoaTouchTextView(ih);
	NSMutableAttributedString* bulk = (NSMutableAttributedString*)state;
	iupAttribSet(ih, "_IUPCOCOATOUCH_BULK_ATTR", NULL);
	if (tv && bulk)
	{
		tv.attributedText = bulk;
		/* grow ih to rendered content so the outer scroll handles overflow */
		tv.scrollEnabled = NO;
		CGFloat fit_w = tv.frame.size.width > 0 ? tv.frame.size.width : tv.contentSize.width;
		CGSize fit = [tv sizeThatFits:CGSizeMake(fit_w, CGFLOAT_MAX)];
		int new_h = (int)ceil(fit.height);
		if (new_h > ih->currentheight)
		{
			ih->userheight = new_h;
			ih->expand &= ~IUP_EXPAND_HEIGHT;
			IupRefresh(ih);
		}
	}
	[bulk release];
}

static NSRange cocoaTouchTextCharRange(Ihandle* ih, int s, int e, NSUInteger text_len)
{
	NSString* str = cocoaTouchTextGetString(ih);
	NSUInteger su, eu;
	if (s < 0) s = 0;
	if (e < s) e = s;
	su = iupCocoaTouchStrCharToUnit(str, s);
	eu = iupCocoaTouchStrCharToUnit(str, e);
	if (eu > text_len) eu = text_len;
	if (su > eu) su = eu;
	return NSMakeRange(su, eu - su);
}

static NSRange cocoaTouchTextResolveFormatRange(Ihandle* ih, Ihandle* tag, NSUInteger text_len)
{
	const char* sel = iupAttribGet(tag, "SELECTION");
	if (sel)
	{
		if (ih->data->is_multiline)
		{
			int l1 = 1, c1 = 1, l2 = 1, c2 = 1;
			if (iupStrToLinColRange(sel, &l1, &c1, &l2, &c2))
			{
				int s = 0, e = 0;
				iupdrvTextConvertLinColToPos(ih, l1, c1, &s);
				iupdrvTextConvertLinColToPos(ih, l2, c2, &e);
				return cocoaTouchTextCharRange(ih, s, e, text_len);
			}
		}
		int s = 0, e = 0;
		if (iupStrToIntInt(sel, &s, &e, ':') == 2)
			return cocoaTouchTextCharRange(ih, s - 1, e - 1, text_len);
	}

	const char* selpos = iupAttribGet(tag, "SELECTIONPOS");
	if (selpos)
	{
		int s = 0, e = 0;
		if (iupStrToIntInt(selpos, &s, &e, ':') == 2)
			return cocoaTouchTextCharRange(ih, s, e, text_len);
	}

	/* undefined on the tag falls back to the control selection, then to the caret */
	NSRange current = cocoaTouchTextSelection(ih);
	if (current.location > text_len) current.location = text_len;
	if (current.location + current.length > text_len) current.length = text_len - current.location;
	return current;
}

static BOOL cocoaTouchTextFontIsSystem(UIFont* font)
{
	if (!font) return YES;
	NSString* name = font.fontName;
	if (!name) return YES;
	return [name hasPrefix:@"."] || [name caseInsensitiveCompare:@"System"] == NSOrderedSame;
}

static CGFloat cocoaTouchTextFontScaleFactor(const char* scale);

static UIFont* cocoaTouchTextTagBuildFont(Ihandle* tag, UIFont* base)
{
	const char* face = iupAttribGet(tag, "FONTFACE");
	const char* size_s = iupAttribGet(tag, "FONTSIZE");
	const char* weight = iupAttribGet(tag, "WEIGHT");
	const char* italic = iupAttribGet(tag, "ITALIC");
	const char* style = iupAttribGet(tag, "FONTSTYLE");
	const char* scale_s = iupAttribGet(tag, "FONTSCALE");

	if (!face && !size_s && !weight && !italic && !style && !scale_s)
		return base;

	UIFont* out = base;
	CGFloat size = base ? base.pointSize : [UIFont systemFontSize];
	if (size_s) { int v = 0; if (iupStrToInt(size_s, &v) && v > 0) size = (CGFloat)v; }
	if (scale_s) size *= cocoaTouchTextFontScaleFactor(scale_s);

	UIFontDescriptorSymbolicTraits base_traits = base ? base.fontDescriptor.symbolicTraits : 0;
	BOOL is_bold = (base_traits & UIFontDescriptorTraitBold) ? YES : NO;
	BOOL is_italic = (base_traits & UIFontDescriptorTraitItalic) ? YES : NO;
	if (style)
	{
		if (iupStrEqualNoCase(style, "BOLD"))          { is_bold = YES; is_italic = NO; }
		else if (iupStrEqualNoCase(style, "ITALIC"))   { is_bold = NO; is_italic = YES; }
		else if (iupStrEqualNoCase(style, "BOLD ITALIC") || iupStrEqualNoCase(style, "BOLDITALIC"))
		{ is_bold = YES; is_italic = YES; }
	}
	if (weight)
		is_bold = (iupStrEqualNoCase(weight, "BOLD") || iupStrEqualNoCase(weight, "SEMIBOLD") || iupStrEqualNoCase(weight, "BLACK")) ? YES : NO;
	if (italic) is_italic = iupStrBoolean(italic) ? YES : NO;

	BOOL named_face = (face && face[0] != '.' && !iupStrEqualNoCase(face, "System"));
	if (named_face)
	{
		const char* mapped = iupCocoaTouchFontFaceName(face);
		UIFont* named = [UIFont fontWithName:iupCocoaTouchStrToNSString(mapped ? mapped : face) size:size];
		if (named) out = named;
	}

	BOOL use_system_factory = !named_face && cocoaTouchTextFontIsSystem(out);

	if (use_system_factory)
	{
		if (is_bold && is_italic)
		{
			UIFont* sys_bold = [UIFont systemFontOfSize:size weight:UIFontWeightBold];
			UIFontDescriptor* fd = [[sys_bold fontDescriptor]
				fontDescriptorWithSymbolicTraits:UIFontDescriptorTraitBold | UIFontDescriptorTraitItalic];
			UIFont* styled = fd ? [UIFont fontWithDescriptor:fd size:size] : nil;
			out = styled ?: sys_bold;
		}
		else if (is_bold)
		{
			out = [UIFont boldSystemFontOfSize:size];
		}
		else if (is_italic)
		{
			out = [UIFont italicSystemFontOfSize:size];
		}
		else
		{
			out = [UIFont systemFontOfSize:size];
		}
	}
	else if (is_bold || is_italic)
	{
		UIFontDescriptorSymbolicTraits t = 0;
		if (is_bold)   t |= UIFontDescriptorTraitBold;
		if (is_italic) t |= UIFontDescriptorTraitItalic;
		UIFontDescriptor* fd = [[out fontDescriptor] fontDescriptorWithSymbolicTraits:t];
		if (fd) { UIFont* styled = [UIFont fontWithDescriptor:fd size:size]; if (styled) out = styled; }
	}
	else if (size_s)
	{
		out = [UIFont fontWithDescriptor:out.fontDescriptor size:size];
	}
	return out;
}

static NSParagraphStyle* cocoaTouchTextTagBuildParagraph(Ihandle* tag)
{
	const char* align = iupAttribGet(tag, "ALIGNMENT");
	const char* indent_s = iupAttribGet(tag, "INDENT");
	const char* space_before_s = iupAttribGet(tag, "SPACEBEFORE");
	const char* space_after_s = iupAttribGet(tag, "SPACEAFTER");
	const char* line_spacing_s = iupAttribGet(tag, "LINESPACING");
	const char* tabs_s = iupAttribGet(tag, "TABSARRAY");
	if (!align && !indent_s && !space_before_s && !space_after_s && !line_spacing_s && !tabs_s) return nil;

	NSMutableParagraphStyle* ps = [[[NSMutableParagraphStyle alloc] init] autorelease];
	if (align)
	{
		if (iupStrEqualNoCase(align, "RIGHT"))   ps.alignment = NSTextAlignmentRight;
		else if (iupStrEqualNoCase(align, "CENTER")) ps.alignment = NSTextAlignmentCenter;
		else if (iupStrEqualNoCase(align, "JUSTIFY")) ps.alignment = NSTextAlignmentJustified;
		else                                         ps.alignment = NSTextAlignmentLeft;
	}
	int v = 0;
	if (indent_s && iupStrToInt(indent_s, &v))        ps.firstLineHeadIndent = (CGFloat)v;
	if (space_before_s && iupStrToInt(space_before_s, &v)) ps.paragraphSpacingBefore = (CGFloat)v;
	if (space_after_s  && iupStrToInt(space_after_s,  &v)) ps.paragraphSpacing       = (CGFloat)v;
	if (line_spacing_s)
	{
		double d = 0; if (iupStrToDouble(line_spacing_s, &d)) ps.lineHeightMultiple = (CGFloat)d;
	}
	if (tabs_s)
	{
		NSMutableArray* stops = [NSMutableArray array];
		char* str = (char*)tabs_s;
		int count = 0;
		while (str && count < 32)
		{
			char* postok = iupStrDupUntil((const char**)&str, ' ');
			if (!postok) break;
			int pos = 0; iupStrToInt(postok, &pos); free(postok);
			char* aligntok = iupStrDupUntil((const char**)&str, ' ');
			if (!aligntok)
			{
				if (!str || !*str) break;
				aligntok = iupStrDup(str);
				str = NULL;
			}
			NSTextAlignment ta = NSTextAlignmentLeft;
			if (iupStrEqualNoCase(aligntok, "RIGHT")) ta = NSTextAlignmentRight;
			else if (iupStrEqualNoCase(aligntok, "CENTER")) ta = NSTextAlignmentCenter;
			free(aligntok);
			[stops addObject:[[[NSTextTab alloc] initWithTextAlignment:ta location:(CGFloat)pos options:@{}] autorelease]];
			count++;
		}
		if ([stops count] > 0) ps.tabStops = stops;
	}
	return ps;
}

static CGFloat cocoaTouchTextFontScaleFactor(const char* scale)
{
	if (iupStrEqualNoCase(scale, "XX-SMALL")) return 0.5787037037037;
	if (iupStrEqualNoCase(scale, "X-SMALL"))  return 0.6444444444444;
	if (iupStrEqualNoCase(scale, "SMALL"))    return 0.8333333333333;
	if (iupStrEqualNoCase(scale, "MEDIUM"))   return 1.0;
	if (iupStrEqualNoCase(scale, "LARGE"))    return 1.2;
	if (iupStrEqualNoCase(scale, "X-LARGE"))  return 1.4399999999999;
	if (iupStrEqualNoCase(scale, "XX-LARGE")) return 1.728;
	double v = 0;
	if (iupStrToDouble(scale, &v) && v > 0) return (CGFloat)v;
	return 1.0;
}

static void cocoaTouchTextApplyTagToAttributes(Ihandle* tag, NSMutableDictionary* attrs, BOOL draw_double)
{
	UIFont* base = attrs[NSFontAttributeName];
	if (!base) base = [UIFont systemFontOfSize:[UIFont systemFontSize]];
	UIFont* styled = cocoaTouchTextTagBuildFont(tag, base);
	if (styled) attrs[NSFontAttributeName] = styled;

	if (iupAttribGetBoolean(tag, "SMALLCAPS"))
	{
		UIFont* f = attrs[NSFontAttributeName];
		if (f)
		{
			UIFontDescriptor* desc = [f.fontDescriptor fontDescriptorByAddingAttributes:@{
				UIFontDescriptorFeatureSettingsAttribute: @[@{
					UIFontFeatureTypeIdentifierKey: @(37),    /* kLowerCaseType */
					UIFontFeatureSelectorIdentifierKey: @(1)  /* kLowerCaseSmallCapsSelector */
				}]
			}];
			UIFont* sc = [UIFont fontWithDescriptor:desc size:f.pointSize];
			if (sc) attrs[NSFontAttributeName] = sc;
		}
	}

	const char* rise = iupAttribGet(tag, "RISE");
	if (rise)
	{
		UIFont* f = attrs[NSFontAttributeName];
		if (iupStrEqualNoCase(rise, "SUPERSCRIPT"))
		{
			if (f)
			{
				attrs[NSFontAttributeName] = [UIFont fontWithDescriptor:f.fontDescriptor size:f.pointSize * 0.6444444444444];
				attrs[NSBaselineOffsetAttributeName] = @(f.pointSize * 0.4);
			}
		}
		else if (iupStrEqualNoCase(rise, "SUBSCRIPT"))
		{
			if (f)
			{
				attrs[NSFontAttributeName] = [UIFont fontWithDescriptor:f.fontDescriptor size:f.pointSize * 0.6444444444444];
				attrs[NSBaselineOffsetAttributeName] = @(-f.pointSize * 0.2);
			}
		}
		else
		{
			int v = 0;
			iupStrToInt(rise, &v);
			attrs[NSBaselineOffsetAttributeName] = @((double)v);
		}
	}

	const char* fg = iupAttribGet(tag, "FGCOLOR");
	if (fg) { UIColor* c = iupCocoaTouchToNativeColor(fg); if (c) attrs[NSForegroundColorAttributeName] = c; }

	const char* bg = iupAttribGet(tag, "BGCOLOR");
	if (bg) { UIColor* c = iupCocoaTouchToNativeColor(bg); if (c) attrs[NSBackgroundColorAttributeName] = c; }

	const char* under = iupAttribGet(tag, "UNDERLINE");
	if (under)
	{
		int style = NSUnderlineStyleNone;
		if (iupStrEqualNoCase(under, "SINGLE"))      style = NSUnderlineStyleSingle;
		else if (iupStrEqualNoCase(under, "DOUBLE")) style = NSUnderlineStyleDouble;
		else if (iupStrEqualNoCase(under, "DOTTED") || iupStrEqualNoCase(under, "DOT"))
			style = NSUnderlineStyleSingle | NSUnderlinePatternDot;
		else if (iupStrBoolean(under))               style = NSUnderlineStyleSingle;
		BOOL own_double = draw_double && style == NSUnderlineStyleDouble;
		attrs[NSUnderlineStyleAttributeName] = @(own_double ? NSUnderlineStyleNone : style);
		attrs[IUPCOCOATOUCH_DOUBLE_UNDERLINE] = @(own_double);
	}

	const char* strike = iupAttribGet(tag, "STRIKEOUT");
	if (strike)
	{
		int style = iupStrBoolean(strike) ? NSUnderlineStyleSingle : NSUnderlineStyleNone;
		attrs[NSStrikethroughStyleAttributeName] = @(style);
	}

	const char* link = iupAttribGet(tag, "LINK");
	if (link)
	{
		NSURL* url = [NSURL URLWithString:iupCocoaTouchStrToNSString(link)];
		if (url) attrs[NSLinkAttributeName] = url;
		if (!iupAttribGet(tag, "FGCOLOR")) attrs[NSForegroundColorAttributeName] = [UIColor systemBlueColor];
		if (!iupAttribGet(tag, "UNDERLINE")) attrs[NSUnderlineStyleAttributeName] = @(NSUnderlineStyleSingle);
	}

	NSParagraphStyle* ps = cocoaTouchTextTagBuildParagraph(tag);
	if (ps) attrs[NSParagraphStyleAttributeName] = ps;
}

static NSAttributedString* cocoaTouchTextBuildImageAttachment(Ihandle* ih, Ihandle* tag)
{
	const char* image_name = iupAttribGet(tag, "IMAGE");
	if (!image_name) return nil;
	UIImage* img = (UIImage*)iupImageGetImage(image_name, ih, 0, NULL);
	if (!img) return nil;
	int img_w = 0, img_h = 0, new_w = 0, new_h = 0;
	iupImageGetInfo(image_name, &img_w, &img_h, NULL);
	const char* aw = iupAttribGet(tag, "WIDTH");
	const char* ah = iupAttribGet(tag, "HEIGHT");
	if (aw) iupStrToInt(aw, &new_w);
	if (ah) iupStrToInt(ah, &new_h);
	NSTextAttachment* att = [[[NSTextAttachment alloc] init] autorelease];
	att.image = img;
	if ((new_w > 0 && new_w != img_w) || (new_h > 0 && new_h != img_h))
	{
		if (new_w <= 0) new_w = img_w;
		if (new_h <= 0) new_h = img_h;
		att.bounds = CGRectMake(0, 0, new_w, new_h);
	}
	return [NSAttributedString attributedStringWithAttachment:att];
}

static NSString* cocoaTouchTextRomanNumeral(int n, BOOL upper)
{
	if (n < 1) return @"";
	static const struct { int v; const char* sym; } roman[] = {
		{1000,"M"},{900,"CM"},{500,"D"},{400,"CD"},{100,"C"},{90,"XC"},
		{50,"L"},{40,"XL"},{10,"X"},{9,"IX"},{5,"V"},{4,"IV"},{1,"I"}
	};
	NSMutableString* s = [NSMutableString string];
	for (int i = 0; i < 13; i++)
	{
		while (n >= roman[i].v) { [s appendFormat:@"%s", roman[i].sym]; n -= roman[i].v; }
	}
	return upper ? s : [s lowercaseString];
}

static NSString* cocoaTouchTextBuildNumberingMarker(const char* numbering, const char* style, int ordinal)
{
	BOOL is_bullet = NO;
	NSString* core = nil;
	if      (iupStrEqualNoCase(numbering, "BULLET"))   { is_bullet = YES; core = @"•"; }
	else if (iupStrEqualNoCase(numbering, "ARABIC"))   core = [NSString stringWithFormat:@"%d", ordinal];
	else if (iupStrEqualNoCase(numbering, "LCLETTER")) core = [NSString stringWithFormat:@"%c", 'a' + ((ordinal - 1) % 26)];
	else if (iupStrEqualNoCase(numbering, "UCLETTER")) core = [NSString stringWithFormat:@"%c", 'A' + ((ordinal - 1) % 26)];
	else if (iupStrEqualNoCase(numbering, "LCROMAN"))  core = cocoaTouchTextRomanNumeral(ordinal, NO);
	else if (iupStrEqualNoCase(numbering, "UCROMAN"))  core = cocoaTouchTextRomanNumeral(ordinal, YES);
	if (!core) return @"";
	if (is_bullet) return @"• ";
	if (style && iupStrEqualNoCase(style, "NONUMBER")) return @"";
	if (style && iupStrEqualNoCase(style, "RIGHTPARENTHESIS")) return [NSString stringWithFormat:@"%@) ", core];
	if (style && iupStrEqualNoCase(style, "PARENTHESES"))      return [NSString stringWithFormat:@"(%@) ", core];
	if (style && iupStrEqualNoCase(style, "PERIOD"))           return [NSString stringWithFormat:@"%@. ", core];
	return [NSString stringWithFormat:@"%@ ", core];
}

IUP_SDK_API void iupdrvTextAddFormatTag(Ihandle* ih, Ihandle* formattag, int bulk)
{
	UITextView* tv = cocoaTouchTextView(ih);
	if (!tv) return;
	BOOL draw_double = NO;
	if (@available(iOS 16.0, *))
		draw_double = tv.textLayoutManager != nil;

	NSMutableAttributedString* attr_string = (NSMutableAttributedString*)iupAttribGet(ih, "_IUPCOCOATOUCH_BULK_ATTR");
	BOOL is_bulk_path = (bulk && attr_string);
	if (!is_bulk_path)
	{
		attr_string = [[[NSMutableAttributedString alloc] initWithAttributedString:tv.attributedText] autorelease];
	}

	NSUInteger text_len = attr_string.length;
	NSRange range = cocoaTouchTextResolveFormatRange(ih, formattag, text_len);
	if (range.length == 0) return;
	if (range.location + range.length > text_len) return;

	if (iupAttribGet(formattag, "IMAGE"))
	{
		NSAttributedString* img_attr = cocoaTouchTextBuildImageAttachment(ih, formattag);
		if (img_attr)
		{
			NSMutableAttributedString* img_mut = [[img_attr mutableCopy] autorelease];
			NSDictionary* at = [attr_string attributesAtIndex:range.location effectiveRange:NULL];
			NSMutableDictionary* keep = [NSMutableDictionary dictionary];
			if (at[NSFontAttributeName]) keep[NSFontAttributeName] = at[NSFontAttributeName];
			if (at[NSParagraphStyleAttributeName]) keep[NSParagraphStyleAttributeName] = at[NSParagraphStyleAttributeName];
			[img_mut addAttributes:keep range:NSMakeRange(0, img_mut.length)];
			[attr_string replaceCharactersInRange:range withAttributedString:img_mut];
			if (!is_bulk_path) tv.attributedText = attr_string;
		}
		return;
	}

	NSMutableArray* sub_ranges = [NSMutableArray array];
	NSMutableArray* sub_fonts = [NSMutableArray array];
	if (range.length > 0 && range.location < text_len)
	{
		[attr_string enumerateAttribute:NSFontAttributeName inRange:range options:0
			usingBlock:^(id value, NSRange sub, BOOL* stop) {
				(void)stop;
				[sub_ranges addObject:[NSValue valueWithRange:sub]];
				[sub_fonts addObject:value ? value : (id)[NSNull null]];
			}];
	}

	if (sub_ranges.count == 0)
	{
		NSMutableDictionary* patch = [NSMutableDictionary dictionary];
		cocoaTouchTextApplyTagToAttributes(formattag, patch, draw_double);
		[attr_string addAttributes:patch range:range];
	}
	else
	{
		for (NSUInteger k = 0; k < sub_ranges.count; k++)
		{
			NSMutableDictionary* patch = [NSMutableDictionary dictionary];
			id sub_font = [sub_fonts objectAtIndex:k];
			if (sub_font != [NSNull null]) patch[NSFontAttributeName] = sub_font;
			cocoaTouchTextApplyTagToAttributes(formattag, patch, draw_double);
			[attr_string addAttributes:patch range:[[sub_ranges objectAtIndex:k] rangeValue]];
		}
	}

	const char* numbering = iupAttribGet(formattag, "NUMBERING");
	if (numbering && !iupStrEqualNoCase(numbering, "NONE"))
	{
		const char* num_style = iupAttribGet(formattag, "NUMBERINGSTYLE");
		int ordinal = 1;
		NSUInteger pos = range.location;
		NSUInteger end = range.location + range.length;
		while (pos < end && pos < attr_string.length)
		{
			NSUInteger para_start = 0, para_end = 0, contents_end = 0;
			[[attr_string string] getParagraphStart:&para_start end:&para_end contentsEnd:&contents_end forRange:NSMakeRange(pos, 0)];
			NSString* marker = cocoaTouchTextBuildNumberingMarker(numbering, num_style, ordinal);
			if (marker.length > 0)
			{
				NSDictionary* attrs_at = [attr_string attributesAtIndex:para_start effectiveRange:NULL];
				NSAttributedString* marker_attr = [[[NSAttributedString alloc] initWithString:marker attributes:attrs_at] autorelease];
				[attr_string insertAttributedString:marker_attr atIndex:para_start];
				end += marker.length;
				pos = para_end + marker.length;
			}
			else pos = para_end;
			ordinal++;
		}
	}

	if (!is_bulk_path)
	{
		tv.attributedText = attr_string;
	}
}

static int cocoaTouchTextSetRemoveFormattingAttrib(Ihandle* ih, const char* value)
{
	(void)value;
	UITextView* tv = cocoaTouchTextView(ih);
	if (!tv) return 0;

	UIFont* base_font = tv.font ? tv.font : [UIFont systemFontOfSize:[UIFont systemFontSize]];
	UIColor* base_color = ((IupCocoaTouchTextView*)tv).defaultColor;
	NSDictionary* attrs = @{
		NSFontAttributeName: base_font,
		NSForegroundColorAttributeName: base_color
	};

	NSMutableAttributedString* bulk = (NSMutableAttributedString*)iupAttribGet(ih, "_IUPCOCOATOUCH_BULK_ATTR");
	NSString* plain = bulk ? bulk.string : (tv.text ?: @"");
	NSAttributedString* reset = [[[NSAttributedString alloc] initWithString:plain attributes:attrs] autorelease];
	if (bulk)
		[bulk setAttributedString:reset];
	else
		tv.attributedText = reset;
	return 0;
}

static NSString* cocoaTouchTextApplyFilter(Ihandle* ih, NSString* text)
{
	if (!text) return text;
	const char* filter = iupAttribGet(ih, "FILTER");
	if (!filter) return text;
	if (iupStrEqualNoCase(filter, "UPPERCASE")) return [text uppercaseString];
	if (iupStrEqualNoCase(filter, "LOWERCASE")) return [text lowercaseString];
	return text;
}

static NSRange cocoaTouchOverwriteRange(Ihandle* ih, NSString* current, NSRange range, NSString* replacement)
{
	if (!iupAttribGetBoolean(ih, "OVERWRITE")) return range;
	if (range.length != 0) return range;
	if (replacement.length != 1) return range;
	unichar ch = [replacement characterAtIndex:0];
	if (ch == '\n' || ch == '\r') return range;
	if (range.location >= current.length) return range;
	unichar next = [current characterAtIndex:range.location];
	if (next == '\n' || next == '\r') return range;
	return NSMakeRange(range.location, 1);
}

/* returns the replacement to actually apply (NC+MASK filtered), or nil to block */
static NSString* cocoaTouchTextValidateEdit(Ihandle* ih, NSString* current, NSRange range, NSString* replacement)
{
	const char* filter = iupAttribGet(ih, "FILTER");
	if (filter && replacement.length > 0 && iupStrEqualNoCase(filter, "NUMBER"))
	{
		NSCharacterSet* non_digit = [[NSCharacterSet decimalDigitCharacterSet] invertedSet];
		if ([replacement rangeOfCharacterFromSet:non_digit].location != NSNotFound)
			return nil;
	}

	NSString* filtered = cocoaTouchTextApplyFilter(ih, replacement);

	if (ih->data->nc > 0)
	{
		NSUInteger new_len = current.length - range.length + filtered.length;
		if ((int)new_len > ih->data->nc) return nil;
	}

	if (ih->data->mask)
	{
		NSString* proposed = [current stringByReplacingCharactersInRange:range withString:filtered];
		if (!iupMaskCheck(ih->data->mask, [proposed UTF8String]))
		{
			IFns fail_cb = (IFns)IupGetCallback(ih, "MASKFAIL_CB");
			if (fail_cb) fail_cb(ih, (char*)[proposed UTF8String]);
			return nil;
		}
	}
	return filtered;
}

/* a single typed or deleted character */
static int cocoaTouchTextTypedKey(NSRange range, NSString* replacement)
{
	if ([replacement length] == 0)
		return range.length == 1 ? K_BS : 0;
	return iupCocoaTouchKeyTextCode(replacement);
}

static void cocoaTouchTextCallCaretCb(Ihandle* ih, NSString* text, NSUInteger unit)
{
	IFniii cb = (IFniii)IupGetCallback(ih, "CARET_CB");
	if (!cb) return;
	int pos = iupCocoaTouchStrUnitToChar(text ? text : @"", unit);
	if (ih->data->disable_callbacks)
	{
		ih->data->last_caret_pos = pos;
		return;
	}
	if (iupAttribGet(ih, "_IUPCOCOATOUCH_USER_EDIT") || pos == ih->data->last_caret_pos) return;
	ih->data->last_caret_pos = pos;
	int lin, col;
	iupdrvTextConvertPosToLinCol(ih, pos, &lin, &col);
	if (cb(ih, lin, col, pos) == IUP_CLOSE) IupExitLoop();
}

static void cocoaTouchTextEditDone(Ihandle* ih, NSString* text, NSUInteger unit)
{
	iupAttribSet(ih, "_IUPCOCOATOUCH_USER_EDIT", NULL);
	IFn cb = (IFn)IupGetCallback(ih, "VALUECHANGED_CB");
	if (cb && cb(ih) == IUP_CLOSE) IupExitLoop();
	if (iupObjectCheck(ih)) cocoaTouchTextCallCaretCb(ih, text, unit);
}

@implementation IupCocoaTouchTextDelegate

- (BOOL)textField:(UITextField*)textField shouldChangeCharactersInRange:(NSRange)range replacementString:(NSString*)replacement
{
	if (!_ihandle) return YES;
	if (iupCocoaTouchKeyText(_ihandle, textField, cocoaTouchTextTypedKey(range, replacement))) return NO;
	if (!iupObjectCheck(_ihandle)) return NO;

	NSString* current = textField.text ? textField.text : @"";
	NSRange effective = cocoaTouchOverwriteRange(_ihandle, current, range, replacement);
	NSString* applied = cocoaTouchTextValidateEdit(_ihandle, current, effective, replacement);
	if (!applied) return NO;

	BOOL replaced = NO;
	IFnis cb = (IFnis)IupGetCallback(_ihandle, "ACTION");
	if (cb)
	{
		const char* applied_utf8 = [applied UTF8String];
		int ret = iupEditCallActionCb(_ihandle, cb, applied_utf8,
			iupCocoaTouchStrUnitToChar(current, effective.location), iupCocoaTouchStrUnitToChar(current, effective.location + effective.length),
			_ihandle->data->mask, _ihandle->data->nc, 0, 1);
		if (!iupObjectCheck(_ihandle)) return NO;
		if (ret == 0) return NO;
		if (ret != -1 && applied_utf8 && applied_utf8[0])
		{
			char rep[2] = { (char)ret, 0 };
			applied = iupCocoaTouchStrToNSString(rep);
			replaced = YES;
		}
	}

	if (replaced || effective.length != range.length || ![applied isEqualToString:replacement])
	{
		NSString* new_text = [current stringByReplacingCharactersInRange:effective withString:applied];
		_ihandle->data->disable_callbacks = 1;
		textField.text = new_text;
		cocoaTouchTextFieldSetSelection(textField, effective.location + applied.length, effective.location + applied.length);
		_ihandle->data->disable_callbacks = 0;
		cocoaTouchTextEditDone(_ihandle, textField.text, cocoaTouchTextFieldSelection(textField).location);
		return NO;
	}
	iupAttribSet(_ihandle, "_IUPCOCOATOUCH_USER_EDIT", "1");
	return YES;
}

- (void)textFieldDidBeginEditing:(UITextField*)textField
{
	(void)textField;
	if (_ihandle) iupCocoaTouchFocusIn(_ihandle);
}

/* soft-keyboard Return -> K_ANY chain, then DEFAULTENTER if unclaimed */
- (BOOL)textFieldShouldReturn:(UITextField*)textField
{
	(void)textField;
	if (!_ihandle) return YES;
	int consumed = 0;
	int ret = iupKeyCallKeyCb(_ihandle, K_CR);
	if (ret == IUP_CLOSE) IupExitLoop();
	if (ret == IUP_IGNORE) consumed = 1;
	if (!consumed) iupKeyProcessNavigation(_ihandle, K_CR, 0);
	return YES;
}

- (void)textFieldDidEndEditing:(UITextField*)textField
{
	(void)textField;
	if (!_ihandle) return;
	iupAttribSet(_ihandle, "_IUPCOCOATOUCH_USER_EDIT", NULL);
	iupCallKillFocusCb(_ihandle);
}

- (void)onFieldEditingChanged:(UITextField*)textField
{
	if (!_ihandle || _ihandle->data->disable_callbacks) return;
	cocoaTouchTextEditDone(_ihandle, textField.text, cocoaTouchTextFieldSelection(textField).location);
}

- (void)textFieldDidChangeSelection:(UITextField*)textField
{
	if (!_ihandle) return;
	cocoaTouchTextCallCaretCb(_ihandle, textField.text, cocoaTouchTextFieldSelection(textField).location);
}

- (BOOL)textView:(UITextView*)textView shouldChangeTextInRange:(NSRange)range replacementText:(NSString*)replacement
{
	if (!_ihandle) return YES;
	if (iupCocoaTouchKeyText(_ihandle, textView, cocoaTouchTextTypedKey(range, replacement))) return NO;
	if (!iupObjectCheck(_ihandle)) return NO;
	NSString* current = textView.textStorage.string;
	NSRange effective = cocoaTouchOverwriteRange(_ihandle, current, range, replacement);
	NSString* applied = cocoaTouchTextValidateEdit(_ihandle, current, effective, replacement);
	if (!applied) return NO;

	BOOL replaced = NO;
	IFnis cb = (IFnis)IupGetCallback(_ihandle, "ACTION");
	if (cb)
	{
		const char* applied_utf8 = [applied UTF8String];
		int ret = iupEditCallActionCb(_ihandle, cb, applied_utf8,
			iupCocoaTouchStrUnitToChar(current, effective.location), iupCocoaTouchStrUnitToChar(current, effective.location + effective.length),
			_ihandle->data->mask, _ihandle->data->nc, 0, 1);
		if (!iupObjectCheck(_ihandle)) return NO;
		if (ret == 0) return NO;
		if (ret != -1 && applied_utf8 && applied_utf8[0])
		{
			char rep[2] = { (char)ret, 0 };
			applied = iupCocoaTouchStrToNSString(rep);
			replaced = YES;
		}
	}

	if (replaced || effective.length != range.length || ![applied isEqualToString:replacement])
	{
		NSString* new_text = [current stringByReplacingCharactersInRange:effective withString:applied];
		_ihandle->data->disable_callbacks = 1;
		textView.text = new_text;
		[textView setSelectedRange:NSMakeRange(effective.location + applied.length, 0)];
		_ihandle->data->disable_callbacks = 0;
		cocoaTouchTextEditDone(_ihandle, textView.textStorage.string, textView.selectedRange.location);
		return NO;
	}
	iupAttribSet(_ihandle, "_IUPCOCOATOUCH_USER_EDIT", "1");
	return YES;
}

- (void)textViewDidBeginEditing:(UITextView*)textView
{
	(void)textView;
	if (_ihandle) iupCocoaTouchFocusIn(_ihandle);
}

- (void)textViewDidEndEditing:(UITextView*)textView
{
	(void)textView;
	if (!_ihandle) return;
	iupAttribSet(_ihandle, "_IUPCOCOATOUCH_USER_EDIT", NULL);
	iupCallKillFocusCb(_ihandle);
}

- (void)textViewDidChange:(UITextView*)textView
{
	if (!_ihandle || _ihandle->data->disable_callbacks) return;
	cocoaTouchTextEditDone(_ihandle, textView.textStorage.string, textView.selectedRange.location);
}

- (void)textViewDidChangeSelection:(UITextView*)textView
{
	if ([textView.superview isKindOfClass:[IupCocoaTouchTextScroll class]])
		[(IupCocoaTouchTextScroll*)textView.superview revealRange:textView.selectedRange];
	if (!_ihandle) return;
	cocoaTouchTextCallCaretCb(_ihandle, textView.textStorage.string, textView.selectedRange.location);
}

- (void)onStepperChanged:(UIStepper*)stepper
{
	if (!_ihandle) return;
	int v = (int)stepper.value;

	if (iupAttribGetBoolean(_ihandle, "SPINAUTO"))
	{
		UITextField* field = cocoaTouchTextField(_ihandle);
		if (field) [field setText:[NSString stringWithFormat:@"%d", v]];
	}

	IFni cb = (IFni)IupGetCallback(_ihandle, "SPIN_CB");
	if (cb && cb(_ihandle, v) == IUP_CLOSE) IupExitLoop();
}

- (BOOL)textView:(UITextView*)textView shouldInteractWithURL:(NSURL*)url inRange:(NSRange)range interaction:(UITextItemInteraction)interaction
{
	(void)textView; (void)url; (void)range; (void)interaction;
	return _ihandle ? NO : YES;
}

/* editable UITextView eats taps for caret placement; tap gesture fires LINK_CB on link ranges */
- (void)onTextViewTap:(UITapGestureRecognizer*)gr
{
	if (!_ihandle) return;
	UITextView* tv = (UITextView*)gr.view;
	UITextPosition* pos = [tv closestPositionToPoint:[gr locationInView:tv]];
	if (!pos) return;
	NSUInteger idx = (NSUInteger)[tv offsetFromPosition:tv.beginningOfDocument toPosition:pos];
	if (idx >= tv.attributedText.length) return;
	NSURL* url = [tv.attributedText attribute:NSLinkAttributeName atIndex:idx effectiveRange:NULL];
	if (!url) return;
	const char* url_c = [url.absoluteString UTF8String];
	IFns cb = (IFns)IupGetCallback(_ihandle, "LINK_CB");
	int rc = IUP_DEFAULT;
	if (cb) rc = cb(_ihandle, (char*)url_c);
	if (rc == IUP_CLOSE) IupExitLoop();
	else if (rc == IUP_DEFAULT) iupTextOpenLink(_ihandle, url_c);
}

- (BOOL)gestureRecognizer:(UIGestureRecognizer*)gr shouldRecognizeSimultaneouslyWithGestureRecognizer:(UIGestureRecognizer*)other
{
	(void)gr; (void)other;
	return YES;
}

@end


static IupCocoaTouchTextDelegate* cocoaTouchTextGetDelegate(id view)
{
	return (IupCocoaTouchTextDelegate*)objc_getAssociatedObject(view, IUPCOCOATOUCH_TEXT_DELEGATE_KEY);
}

static int cocoaTouchTextSetValueAttrib(Ihandle* ih, const char* value)
{
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	if (spin && iupAttribGetBoolean(ih, "SPINAUTO"))
	{
		int v = 0;
		iupStrToInt(value, &v);
		spin.stepper.value = (double)v;
		spin.field.text = [NSString stringWithFormat:@"%d", (int)spin.stepper.value];
		return 0;
	}
	NSString* s = value ? iupCocoaTouchStrToNSString(value) : @"";
	cocoaTouchTextSetString(ih, s);
	return 0;
}

static char* cocoaTouchTextGetValueAttrib(Ihandle* ih)
{
	NSString* s = cocoaTouchTextGetString(ih);
	return s ? iupStrReturnStr([s UTF8String]) : "";
}

static int cocoaTouchTextSetCueBannerAttrib(Ihandle* ih, const char* value)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (!f) return 0;
	f.placeholder = value ? iupCocoaTouchStrToNSString(value) : @"";
	return 1;
}

static int cocoaTouchTextSetBgColorAttrib(Ihandle* ih, const char* value)
{
	UIColor* color = iupCocoaTouchToNativeColor(value);
	if (!color) return 0;
	if (!iupGlobalDefaultColorChanged("TXTBGCOLOR") && iupStrEqualNoCase(value, IupGetGlobal("TXTBGCOLOR"))) color = nil;

	UITextField* field = cocoaTouchTextField(ih);
	if (field) [field setBackgroundColor:color];
	UITextView* view = cocoaTouchTextView(ih);
	if (view) [view setBackgroundColor:color];
	return 1;
}

/* runs without a color of their own follow the default; format tag colors stay */
static void cocoaTouchTextViewSetDefaultColor(IupCocoaTouchTextView* v, UIColor* color)
{
	UIColor* old = v.defaultColor;
	NSTextStorage* ts = v.textStorage;
	[ts beginEditing];
	[ts enumerateAttribute:NSForegroundColorAttributeName inRange:NSMakeRange(0, ts.length) options:0
	            usingBlock:^(id fg, NSRange range, BOOL* stop) {
		(void)stop;
		if (!fg || [fg isEqual:old])
			[ts addAttribute:NSForegroundColorAttributeName value:color range:range];
	}];
	[ts endEditing];
	NSMutableDictionary* attrs = [[v.typingAttributes mutableCopy] autorelease];
	attrs[NSForegroundColorAttributeName] = color;
	v.typingAttributes = attrs;
	v.defaultColor = color;
}

static int cocoaTouchTextSetFgColorAttrib(Ihandle* ih, const char* value)
{
	UIColor* color = iupCocoaTouchToNativeColor(value);
	if (!color) return 0;
	if (!iupGlobalDefaultColorChanged("TXTFGCOLOR") && iupStrEqualNoCase(value, IupGetGlobal("TXTFGCOLOR"))) color = [UIColor labelColor];

	UITextField* field = cocoaTouchTextField(ih);
	if (field) [field setTextColor:color];
	UITextView* view = cocoaTouchTextView(ih);
	if (view) cocoaTouchTextViewSetDefaultColor((IupCocoaTouchTextView*)view, color);
	return 1;
}

static int cocoaTouchTextSetReadOnlyAttrib(Ihandle* ih, const char* value)
{
	BOOL read_only = iupStrBoolean(value) ? YES : NO;
	UITextField* f = cocoaTouchTextField(ih);
	if (f) { f.enabled = !read_only; return 0; }
	UITextView* v = cocoaTouchTextView(ih);
	if (v) v.editable = !read_only;
	return 0;
}

static char* cocoaTouchTextGetReadOnlyAttrib(Ihandle* ih)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (f) return iupStrReturnBoolean(!f.enabled);
	UITextView* v = cocoaTouchTextView(ih);
	if (v) return iupStrReturnBoolean(!v.editable);
	return "NO";
}

static int cocoaTouchTextSetAutoCorrectAttrib(Ihandle* ih, const char* value)
{
	if (iupAttribGetBoolean(ih, "SPIN") || iupAttribGetBoolean(ih, "PASSWORD"))
		return 1;

	BOOL on = iupStrBoolean(value) ? YES : NO;
	UITextAutocorrectionType correction = on ? UITextAutocorrectionTypeYes : UITextAutocorrectionTypeNo;
	UITextSpellCheckingType spelling = on ? UITextSpellCheckingTypeYes : UITextSpellCheckingTypeNo;
	UITextAutocapitalizationType capitals = on ? UITextAutocapitalizationTypeSentences : UITextAutocapitalizationTypeNone;
	UITextSmartQuotesType quotes = on ? UITextSmartQuotesTypeYes : UITextSmartQuotesTypeNo;
	UITextSmartDashesType dashes = on ? UITextSmartDashesTypeYes : UITextSmartDashesTypeNo;

	UITextField* f = cocoaTouchTextField(ih);
	UITextView* v = f ? nil : cocoaTouchTextView(ih);
	UIView<UITextInput>* input = f ? (UIView<UITextInput>*)f : (UIView<UITextInput>*)v;
	if (f)
	{
		f.autocorrectionType = correction;
		f.spellCheckingType = spelling;
		f.autocapitalizationType = capitals;
		f.smartQuotesType = quotes;
		f.smartDashesType = dashes;
	}
	else if (v)
	{
		v.autocorrectionType = correction;
		v.spellCheckingType = spelling;
		v.autocapitalizationType = capitals;
		v.smartQuotesType = quotes;
		v.smartDashesType = dashes;
	}
	/* a focused input keeps its keyboard configuration until reloaded */
	if (input && [input isFirstResponder])
		[input reloadInputViews];
	return 1;
}

static int cocoaTouchTextSetPasswordAttrib(Ihandle* ih, const char* value)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (!f) return 0;
	f.secureTextEntry = iupStrBoolean(value) ? YES : NO;
	return 1;
}

static int cocoaTouchTextSetAlignmentAttrib(Ihandle* ih, const char* value)
{
	NSTextAlignment a = NSTextAlignmentLeft;
	if (iupStrEqualNoCase(value, "ARIGHT") || iupStrEqualNoCase(value, "RIGHT"))  a = NSTextAlignmentRight;
	else if (iupStrEqualNoCase(value, "ACENTER") || iupStrEqualNoCase(value, "CENTER")) a = NSTextAlignmentCenter;

	UITextField* f = cocoaTouchTextField(ih);
	if (f) { f.textAlignment = a; return 1; }
	UITextView* v = cocoaTouchTextView(ih);
	if (v) v.textAlignment = a;
	return 1;
}

static int cocoaTouchTextSetBorderAttrib(Ihandle* ih, const char* value)
{
	BOOL on = iupStrBoolean(value) ? YES : NO;
	UITextField* f = cocoaTouchTextField(ih);
	if (f)
	{
		f.borderStyle = on ? UITextBorderStyleRoundedRect : UITextBorderStyleNone;
		return 1;
	}
	UIView* v = cocoaTouchTextView(ih) ? (UIView*)ih->handle : nil;
	if (v)
	{
		v.layer.borderWidth = on ? 1.0 : 0.0;
		v.layer.borderColor = on ? [UIColor separatorColor].CGColor : nil;
		v.layer.cornerRadius = on ? 5.0 : 0.0;
		if (on)
		{
			iupCocoaTouchRegisterThemeRefresh(v, ^(UIView* view) {
				view.layer.borderColor = [UIColor separatorColor].CGColor;
			});
		}
	}
	return 1;
}

static int cocoaTouchTextSetPaddingAttrib(Ihandle* ih, const char* value)
{
	int hp = 0, vp = 0;
	iupStrToIntInt(value, &hp, &vp, 'x');
	ih->data->horiz_padding = hp;
	ih->data->vert_padding  = vp;

	UITextView* v = cocoaTouchTextView(ih);
	if (v) v.textContainerInset = UIEdgeInsetsMake(vp, hp, vp, hp);
	return 0;
}

static int cocoaTouchTextSetTabSizeAttrib(Ihandle* ih, const char* value)
{
	UITextView* v = cocoaTouchTextView(ih);
	if (!v) return 0;
	int tabs = 0;
	if (!iupStrToInt(value, &tabs) || tabs <= 0) return 0;

	UIFont* font = v.font;
	if (!font) return 0;
	CGFloat space_width = [@" " sizeWithAttributes:@{NSFontAttributeName: font}].width;

	NSMutableParagraphStyle* ps = [[[NSMutableParagraphStyle alloc] init] autorelease];
	ps.defaultTabInterval = space_width * tabs;
	ps.tabStops = @[];

	NSMutableDictionary* attrs = [[v.typingAttributes mutableCopy] autorelease];
	attrs[NSParagraphStyleAttributeName] = ps;
	v.typingAttributes = attrs;
	return 1;
}

static char* cocoaTouchTextGetCountAttrib(Ihandle* ih)
{
	NSString* s = cocoaTouchTextGetString(ih);
	return iupStrReturnInt(iupCocoaTouchStrUnitToChar(s, s.length));
}

static char* cocoaTouchTextGetLineCountAttrib(Ihandle* ih)
{
	if (!ih->data->is_multiline) return "1";
	NSString* s = cocoaTouchTextGetString(ih);
	NSUInteger line_start;
	return iupStrReturnInt(cocoaTouchTextCountLines(s, s.length, &line_start) + 1);
}

static char* cocoaTouchTextGetLineValueAttrib(Ihandle* ih)
{
	NSString* s = cocoaTouchTextGetString(ih);
	if (!ih->data->is_multiline) return iupStrReturnStr([s UTF8String]);
	NSRange r = cocoaTouchTextSelection(ih);
	NSUInteger caret = r.location;
	if (caret > s.length) caret = s.length;
	NSRange line = [s lineRangeForRange:NSMakeRange(caret, 0)];
	if (line.length > 0 && [s characterAtIndex:line.location + line.length - 1] == '\n')
		line.length--;
	NSString* sub = [s substringWithRange:line];
	return iupStrReturnStr([sub UTF8String]);
}

static char* cocoaTouchTextGetSelectedTextAttrib(Ihandle* ih)
{
	NSRange r = cocoaTouchTextSelection(ih);
	if (r.length == 0) return NULL;
	NSString* s = cocoaTouchTextGetString(ih);
	if (r.location + r.length > s.length) return NULL;
	NSString* sub = [s substringWithRange:r];
	return iupStrReturnStr([sub UTF8String]);
}

static int cocoaTouchTextSetSelectedTextAttrib(Ihandle* ih, const char* value)
{
	NSRange r = cocoaTouchTextSelection(ih);
	if (r.length == 0) return 0;
	NSString* current = cocoaTouchTextGetString(ih);
	NSString* replacement = value ? iupCocoaTouchStrToNSString(value) : @"";
	if (r.location > current.length) r.location = current.length;
	if (r.location + r.length > current.length) r.length = current.length - r.location;

	NSString* new_text = [current stringByReplacingCharactersInRange:r withString:replacement];
	cocoaTouchTextSetString(ih, new_text);
	cocoaTouchTextSetSelection(ih, r.location + replacement.length, r.location + replacement.length);
	return 0;
}

static char* cocoaTouchTextGetScrollVisibleAttrib(Ihandle* ih)
{
	if (!ih->data->is_multiline) return "NO";
	UITextView* v = cocoaTouchTextView(ih);
	if (!v) return "NO";
	if (!v.scrollEnabled) return "NO";
	UIScrollView* hs = [v.superview isKindOfClass:[IupCocoaTouchTextScroll class]] ? (UIScrollView*)v.superview : v;
	int sb_h = 0, sb_v = 0;
	if (hs.showsHorizontalScrollIndicator && hs.contentSize.width > hs.bounds.size.width) sb_h = 1;
	if (v.showsVerticalScrollIndicator && v.contentSize.height > v.bounds.size.height) sb_v = 1;
	if (sb_h && sb_v) return "YES";
	if (sb_h) return "HORIZONTAL";
	if (sb_v) return "VERTICAL";
	return "NO";
}

static char* cocoaTouchTextGetSelectionAttrib(Ihandle* ih)
{
	int s, e;
	cocoaTouchTextCharSelection(ih, &s, &e);
	if (s == e) return NULL;
	if (ih->data->is_multiline)
	{
		int lin1, col1, lin2, col2;
		iupdrvTextConvertPosToLinCol(ih, s, &lin1, &col1);
		iupdrvTextConvertPosToLinCol(ih, e, &lin2, &col2);
		return iupStrReturnStrf("%d,%d:%d,%d", lin1, col1, lin2, col2);
	}
	return iupStrReturnIntInt(s + 1, e + 1, ':');
}

static int cocoaTouchTextSetSelectionAttrib(Ihandle* ih, const char* value)
{
	if (!value || iupStrEqualNoCase(value, "NONE"))
	{
		NSUInteger len = cocoaTouchTextGetString(ih).length;
		cocoaTouchTextSetSelection(ih, len, len);
		return 0;
	}
	if (iupStrEqualNoCase(value, "ALL"))
	{
		NSUInteger len = cocoaTouchTextGetString(ih).length;
		cocoaTouchTextSetSelection(ih, 0, len);
		return 0;
	}

	int s = 0, e = 0;
	if (ih->data->is_multiline)
	{
		int lin1 = 1, col1 = 1, lin2 = 1, col2 = 1;
		if (!iupStrToLinColRange(value, &lin1, &col1, &lin2, &col2)) return 0;
		iupdrvTextConvertLinColToPos(ih, lin1, col1, &s);
		iupdrvTextConvertLinColToPos(ih, lin2, col2, &e);
	}
	else
	{
		if (iupStrToIntInt(value, &s, &e, ':') != 2) return 0;
		s--; e--;  /* 1-based → 0-based */
	}
	if (s < 0) s = 0;
	if (e < s) e = s;
	cocoaTouchTextSetCharSelection(ih, s, e);
	return 0;
}

static char* cocoaTouchTextGetSelectionPosAttrib(Ihandle* ih)
{
	int s, e;
	cocoaTouchTextCharSelection(ih, &s, &e);
	if (s == e) return NULL;
	return iupStrReturnIntInt(s, e, ':');
}

static int cocoaTouchTextSetSelectionPosAttrib(Ihandle* ih, const char* value)
{
	if (!value || iupStrEqualNoCase(value, "NONE"))
	{
		NSUInteger len = cocoaTouchTextGetString(ih).length;
		cocoaTouchTextSetSelection(ih, len, len);
		return 0;
	}
	if (iupStrEqualNoCase(value, "ALL"))
	{
		NSUInteger len = cocoaTouchTextGetString(ih).length;
		cocoaTouchTextSetSelection(ih, 0, len);
		return 0;
	}
	int s = 0, e = 0;
	if (iupStrToIntInt(value, &s, &e, ':') != 2) return 0;
	if (s < 0) s = 0;
	if (e < s) e = s;
	cocoaTouchTextSetCharSelection(ih, s, e);
	return 0;
}

static char* cocoaTouchTextGetCaretAttrib(Ihandle* ih)
{
	int pos, end;
	cocoaTouchTextCharSelection(ih, &pos, &end);
	if (ih->data->is_multiline)
	{
		int lin, col;
		iupdrvTextConvertPosToLinCol(ih, pos, &lin, &col);
		return iupStrReturnIntInt(lin, col, ',');
	}
	return iupStrReturnInt(pos + 1);
}

static int cocoaTouchTextSetCaretAttrib(Ihandle* ih, const char* value)
{
	if (!value) return 0;
	int pos = 0;
	if (ih->data->is_multiline)
	{
		int lin = 1, col = 1;
		if (iupStrToIntInt(value, &lin, &col, ',') < 1) return 0;
		iupdrvTextConvertLinColToPos(ih, lin, col, &pos);
	}
	else
	{
		if (!iupStrToInt(value, &pos)) return 0;
		pos--;
		if (pos < 0) pos = 0;
	}
	cocoaTouchTextSetCharSelection(ih, pos, pos);
	return 0;
}

static char* cocoaTouchTextGetCaretPosAttrib(Ihandle* ih)
{
	int pos, end;
	cocoaTouchTextCharSelection(ih, &pos, &end);
	return iupStrReturnInt(pos);
}

static int cocoaTouchTextSetCaretPosAttrib(Ihandle* ih, const char* value)
{
	int pos = 0;
	if (!value || !iupStrToInt(value, &pos)) return 0;
	if (pos < 0) pos = 0;
	cocoaTouchTextSetCharSelection(ih, pos, pos);
	return 0;
}

static int cocoaTouchTextSetInsertAttrib(Ihandle* ih, const char* value)
{
	if (!value) return 0;
	NSRange r = cocoaTouchTextSelection(ih);
	NSString* ins = iupCocoaTouchStrToNSString(value);
	NSString* current = cocoaTouchTextGetString(ih);
	NSString* new_text = [current stringByReplacingCharactersInRange:r withString:ins];
	cocoaTouchTextSetString(ih, new_text);
	NSUInteger new_caret = r.location + ins.length;
	cocoaTouchTextSetSelection(ih, new_caret, new_caret);
	return 0;
}

static int cocoaTouchTextSetAppendAttrib(Ihandle* ih, const char* value)
{
	if (!value) return 0;
	NSString* append = iupCocoaTouchStrToNSString(value);

	UITextView* tv = cocoaTouchTextView(ih);
	if (tv)
	{
		NSString* sep = @"";
		if (tv.textStorage.length > 0 && ih->data->is_multiline && ih->data->append_newline)
			sep = @"\n";
		NSDictionary* attrs = @{
			NSFontAttributeName: tv.font ? tv.font : [UIFont systemFontOfSize:[UIFont systemFontSize]],
			NSForegroundColorAttributeName: ((IupCocoaTouchTextView*)tv).defaultColor
		};
		NSAttributedString* tail = [[NSAttributedString alloc] initWithString:[sep stringByAppendingString:append]
			attributes:attrs];
		[tv.textStorage appendAttributedString:tail];
		[tail release];
		if (ih->data->append_scroll && !iupAttribGet(ih, "_IUPCOCOATOUCH_SCROLLEND_QUEUED"))
		{
			iupAttribSet(ih, "_IUPCOCOATOUCH_SCROLLEND_QUEUED", "1");
			iupCocoaTouchRunLater(^{
				if (!iupObjectCheck(ih)) return;
				iupAttribSet(ih, "_IUPCOCOATOUCH_SCROLLEND_QUEUED", NULL);
				UITextView* v = cocoaTouchTextView(ih);
				if (v) cocoaTouchTextScrollRangeToVisible(v, NSMakeRange(v.textStorage.length, 0));
			});
		}
		return 0;
	}

	UITextField* f = cocoaTouchTextField(ih);
	if (f)
	{
		NSString* current = f.text ? f.text : @"";
		f.text = [current stringByAppendingString:append];
	}
	return 0;
}

static int cocoaTouchTextSetScrollToAttrib(Ihandle* ih, const char* value)
{
	if (!value) return 0;
	int pos = 0;
	if (ih->data->is_multiline)
	{
		int lin = 1, col = 1;
		if (iupStrToIntInt(value, &lin, &col, ',') >= 1)
			iupdrvTextConvertLinColToPos(ih, lin, col, &pos);
	}
	else
	{
		iupStrToInt(value, &pos);
		pos--;
		if (pos < 0) pos = 0;
	}
	NSUInteger unit = iupCocoaTouchStrCharToUnit(cocoaTouchTextGetString(ih), pos);
	UITextView* v = cocoaTouchTextView(ih);
	if (v)
	{
		cocoaTouchTextScrollRangeToVisible(v, NSMakeRange(unit, 0));
		return 0;
	}
	UITextField* f = cocoaTouchTextField(ih);
	if (f) cocoaTouchTextFieldSetSelection(f, unit, unit);
	return 0;
}

IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos)
{
	UITextView* v = cocoaTouchTextView(ih);
	if (!v) return;
	NSUInteger unit = iupCocoaTouchStrCharToUnit(cocoaTouchTextGetString(ih), pos);
	v.selectedRange = NSMakeRange(unit, 0);
	dispatch_async(dispatch_get_main_queue(), ^{
		UITextPosition* p = [v positionFromPosition:v.beginningOfDocument offset:(NSInteger)unit];
		if (!p) return;
		[v.layoutManager ensureLayoutForTextContainer:v.textContainer];
		CGRect caret = [v caretRectForPosition:p];
		UIScrollView* scroller = v;
		if (!v.scrollEnabled)
		{
			UIView* parent = v.superview;
			while (parent && !([parent isKindOfClass:[UIScrollView class]] && ((UIScrollView*)parent).contentSize.height > parent.bounds.size.height))
				parent = parent.superview;
			if (!parent) return;
			scroller = (UIScrollView*)parent;
			caret = [v convertRect:caret toView:scroller];
		}
		CGFloat max_y = scroller.contentSize.height + scroller.adjustedContentInset.bottom - scroller.bounds.size.height;
		CGFloat y = caret.origin.y;
		if (y > max_y) y = max_y;
		if (y < -scroller.adjustedContentInset.top) y = -scroller.adjustedContentInset.top;
		[scroller setContentOffset:CGPointMake(scroller.contentOffset.x, y) animated:NO];
	});
}

static int cocoaTouchTextSetScrollToPosAttrib(Ihandle* ih, const char* value)
{
	int pos = 0;
	if (!value || !iupStrToInt(value, &pos)) return 0;
	if (pos < 0) pos = 0;
	NSUInteger unit = iupCocoaTouchStrCharToUnit(cocoaTouchTextGetString(ih), pos);
	UITextView* v = cocoaTouchTextView(ih);
	if (v) { cocoaTouchTextScrollRangeToVisible(v, NSMakeRange(unit, 0)); return 0; }
	UITextField* f = cocoaTouchTextField(ih);
	if (f) cocoaTouchTextFieldSetSelection(f, unit, unit);
	return 0;
}

static int cocoaTouchTextSetClipboardAttrib(Ihandle* ih, const char* value)
{
	UIPasteboard* pb = [UIPasteboard generalPasteboard];
	if (iupStrEqualNoCase(value, "COPY"))
	{
		char* sel = cocoaTouchTextGetSelectedTextAttrib(ih);
		if (sel) [pb setString:iupCocoaTouchStrToNSString(sel)];
	}
	else if (iupStrEqualNoCase(value, "CUT"))
	{
		char* sel = cocoaTouchTextGetSelectedTextAttrib(ih);
		if (sel)
		{
			[pb setString:iupCocoaTouchStrToNSString(sel)];
			cocoaTouchTextSetSelectedTextAttrib(ih, "");
		}
	}
	else if (iupStrEqualNoCase(value, "PASTE"))
	{
		NSString* clip = [pb string];
		if (clip) cocoaTouchTextSetSelectedTextAttrib(ih, [clip UTF8String]);
	}
	else if (iupStrEqualNoCase(value, "CLEAR"))
	{
		cocoaTouchTextSetSelectedTextAttrib(ih, "");
	}
	else if (iupStrEqualNoCase(value, "UNDO") || iupStrEqualNoCase(value, "REDO") || iupStrEqualNoCase(value, "CLEARUNDO"))
	{
		UIResponder* responder = (UIResponder*)cocoaTouchTextView(ih);
		if (!responder) responder = (UIResponder*)cocoaTouchTextField(ih);
		NSUndoManager* mgr = responder ? responder.undoManager : nil;
		if (!mgr) return 0;
		if (iupStrEqualNoCase(value, "UNDO"))
		{
			if ([mgr canUndo]) [mgr undo];
		}
		else if (iupStrEqualNoCase(value, "REDO"))
		{
			if ([mgr canRedo]) [mgr redo];
		}
		else
		{
			[mgr removeAllActions];
		}
	}
	return 0;
}

static int cocoaTouchTextSetFilterAttrib(Ihandle* ih, const char* value)
{
	UITextField* f = cocoaTouchTextField(ih);
	if (f && value && iupStrEqualNoCase(value, "NUMBER"))
	{
		f.keyboardType = UIKeyboardTypeNumbersAndPunctuation;
	}
	return 1;
}

static int cocoaTouchTextSetNCAttrib(Ihandle* ih, const char* value)
{
	int nc = 0;
	if (value) iupStrToInt(value, &nc);
	if (nc < 0) nc = 0;
	ih->data->nc = nc;
	return 1;
}

static int cocoaTouchTextSetSpinValueAttrib(Ihandle* ih, const char* value)
{
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	if (!spin || !value) return 0;
	int v = 0;
	iupStrToInt(value, &v);
	spin.stepper.value = (double)v;
	if (iupAttribGetBoolean(ih, "SPINAUTO"))
	{
		spin.field.text = [NSString stringWithFormat:@"%d", v];
	}
	return 0;
}

static char* cocoaTouchTextGetSpinValueAttrib(Ihandle* ih)
{
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	if (!spin) return NULL;
	return iupStrReturnInt((int)spin.stepper.value);
}

static int cocoaTouchTextSetSpinMinAttrib(Ihandle* ih, const char* value)
{
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	if (!spin) return 1;
	int v = 0;
	if (value) iupStrToInt(value, &v);
	spin.stepper.minimumValue = (double)v;
	return 1;
}

static int cocoaTouchTextSetSpinMaxAttrib(Ihandle* ih, const char* value)
{
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	if (!spin) return 1;
	int v = 100;
	if (value) iupStrToInt(value, &v);
	spin.stepper.maximumValue = (double)v;
	return 1;
}

static int cocoaTouchTextSetSpinIncAttrib(Ihandle* ih, const char* value)
{
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	if (!spin) return 1;
	int v = 1;
	if (value) iupStrToInt(value, &v);
	if (v < 1) v = 1;
	spin.stepper.stepValue = (double)v;
	return 1;
}

static int cocoaTouchTextSetSpinWrapAttrib(Ihandle* ih, const char* value)
{
	IupCocoaTouchSpinView* spin = cocoaTouchTextSpin(ih);
	if (!spin) return 1;
	spin.stepper.wraps = iupStrBoolean(value) ? YES : NO;
	return 1;
}

/* --- map / unmap ------------------------------------------------------ */

static void cocoaTouchTextWireFieldDelegate(UITextField* field, Ihandle* ih)
{
	IupCocoaTouchTextDelegate* delegate = [[IupCocoaTouchTextDelegate alloc] init];
	delegate.ihandle = ih;
	field.delegate = delegate;
	[field addTarget:delegate action:@selector(onFieldEditingChanged:) forControlEvents:UIControlEventEditingChanged];
	objc_setAssociatedObject(field, IUPCOCOATOUCH_TEXT_DELEGATE_KEY, delegate, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	[delegate release];
}

static void cocoaTouchTextWireViewDelegate(UITextView* view, Ihandle* ih)
{
	IupCocoaTouchTextDelegate* delegate = [[IupCocoaTouchTextDelegate alloc] init];
	delegate.ihandle = ih;
	view.delegate = delegate;
	objc_setAssociatedObject(view, IUPCOCOATOUCH_TEXT_DELEGATE_KEY, delegate, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
	UITapGestureRecognizer* tap = [[UITapGestureRecognizer alloc] initWithTarget:delegate action:@selector(onTextViewTap:)];
	tap.delegate = delegate;
	[view addGestureRecognizer:tap];
	[tap release];
	[delegate release];
}

static int cocoaTouchTextMapMethod(Ihandle* ih)
{
	UIView* view = nil;

	if (ih->data->is_multiline)
	{
		IupCocoaTouchTextView* tv = [[IupCocoaTouchTextView alloc] initWithFrame:CGRectZero];
		tv.ihandle = ih;
		tv.font = [UIFont systemFontOfSize:[UIFont systemFontSize]];
		tv.textContainerInset = UIEdgeInsetsZero;
		ih->data->has_formatting = 1;
		cocoaTouchTextWireViewDelegate(tv, ih);
		view = tv;
		if (iupAttribGetBoolean(ih, "WORDWRAP"))
			ih->data->sb &= ~IUP_SB_HORIZ;
		else
		{
			tv.unwrapped = YES;
			view = [[IupCocoaTouchTextScroll alloc] initWithTextView:tv];
			[tv release];
		}
	}
	else if (iupAttribGetBoolean(ih, "SPIN"))
	{
		IupCocoaTouchSpinView* spin = [[IupCocoaTouchSpinView alloc] initWithFrame:CGRectZero ihandle:ih];
		ih->data->has_formatting = 0;
		cocoaTouchTextWireFieldDelegate(spin.field, ih);

		IupCocoaTouchTextDelegate* delegate = cocoaTouchTextGetDelegate(spin.field);
		[spin.stepper addTarget:delegate action:@selector(onStepperChanged:)
		          forControlEvents:UIControlEventValueChanged];

		if (!iupAttribGet(ih, "SPINAUTO")) iupAttribSet(ih, "SPINAUTO", "YES");

		int spin_min = 0, spin_max = 100, spin_inc = 1;
		iupStrToInt(iupAttribGetStr(ih, "SPINMIN"), &spin_min);
		iupStrToInt(iupAttribGetStr(ih, "SPINMAX"), &spin_max);
		iupStrToInt(iupAttribGetStr(ih, "SPININC"), &spin_inc);
		if (spin_max <= spin_min) spin_max = spin_min + 1;

		/* Expand-first ordering keeps UIStepper's min < max invariant satisfied. */
		if (spin_max > spin.stepper.maximumValue)
		{
			spin.stepper.maximumValue = (double)spin_max;
			spin.stepper.minimumValue = (double)spin_min;
		}
		else
		{
			spin.stepper.minimumValue = (double)spin_min;
			spin.stepper.maximumValue = (double)spin_max;
		}
		spin.stepper.stepValue = (double)(spin_inc > 0 ? spin_inc : 1);

		const char* val = iupAttribGet(ih, "VALUE");
		int v = spin_min;
		if (val && *val) iupStrToInt(val, &v);
		if (v < spin_min) v = spin_min;
		if (v > spin_max) v = spin_max;
		spin.stepper.value = (double)v;
		spin.field.text = [NSString stringWithFormat:@"%d", v];

		view = spin;
	}
	else
	{
		IupCocoaTouchTextField* field = [[IupCocoaTouchTextField alloc] initWithFrame:CGRectZero];
		field.ihandle = ih;
		field.borderStyle = UITextBorderStyleRoundedRect;
		if (iupAttribGetBoolean(ih, "PASSWORD")) [field setSecureTextEntry:YES];
		ih->data->has_formatting = 0;
		cocoaTouchTextWireFieldDelegate(field, ih);
		view = field;
	}

	ih->handle = view;
	iupCocoaTouchAddToParent(ih);

	if (ih->data->is_multiline && iupAttribGetBoolean(ih, "BORDER"))
		cocoaTouchTextSetBorderAttrib(ih, "YES");

	if (ih->data->formattags) iupTextUpdateFormatTags(ih);

	return IUP_NOERROR;
}

IUP_SDK_API int iupdrvTextGetFormatTags(Ihandle* ih, Ihandle* bulk_tag)
{
	if (!ih->data->is_multiline || !ih->data->has_formatting)
		return 0;

	UITextView* tv = cocoaTouchTextView(ih);
	if (!tv)
		return 0;

	NSTextStorage* storage = tv.textStorage;
	NSUInteger length = storage.length;

	[storage enumerateAttributesInRange:NSMakeRange(0, length)
	                            options:0
	                         usingBlock:^(NSDictionary<NSAttributedStringKey, id>* attrs, NSRange range, BOOL* stop)
	{
		Ihandle* formattag = IupUser();
		IupSetStrf(formattag, "SELECTIONPOS", "%d:%d", iupCocoaTouchStrUnitToChar(storage.string, range.location), iupCocoaTouchStrUnitToChar(storage.string, range.location + range.length));
		IupAppend(bulk_tag, formattag);

		UIFont* font = attrs[NSFontAttributeName];
		if (font)
		{
			UIFontDescriptorSymbolicTraits traits = font.fontDescriptor.symbolicTraits;
			IupSetAttribute(formattag, "WEIGHT", (traits & UIFontDescriptorTraitBold) ? "BOLD" : "NORMAL");
			IupSetAttribute(formattag, "ITALIC", (traits & UIFontDescriptorTraitItalic) ? "YES" : "NO");
			IupSetStrAttribute(formattag, "FONTFACE", [font.familyName UTF8String]);
			IupSetInt(formattag, "FONTSIZE", (int)(font.pointSize + 0.5));
		}

		NSNumber* strike = attrs[NSStrikethroughStyleAttributeName];
		IupSetAttribute(formattag, "STRIKEOUT", (strike && strike.intValue != 0) ? "YES" : "NO");

		id link = attrs[NSLinkAttributeName];
		if (link)
		{
			NSString* url = [link isKindOfClass:[NSURL class]] ? [(NSURL*)link absoluteString] : (NSString*)link;
			if (url)
				IupSetStrAttribute(formattag, "LINK", [url UTF8String]);
		}

		NSParagraphStyle* ps = attrs[NSParagraphStyleAttributeName];
		if (ps)
		{
			CGFloat indent = ps.firstLineHeadIndent > 0 ? ps.firstLineHeadIndent : ps.headIndent;
			if (indent > 0)
				IupSetInt(formattag, "INDENT", (int)indent);
		}

		(void)stop;
	}];

	return 1;
}

static int cocoaTouchTextSetSilent(Ihandle* ih, const char* value, IattribSetFunc set)
{
	int saved = ih->data->disable_callbacks, ret;
	ih->data->disable_callbacks = 1;
	ret = set(ih, value);
	ih->data->disable_callbacks = saved;
	if (ih->handle && IupGetCallback(ih, "CARET_CB")) ih->data->last_caret_pos = IupGetInt(ih, "CARETPOS");
	return ret;
}

static int cocoaTouchTextSetValueAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetValueAttrib);
}

static int cocoaTouchTextSetSelectedTextAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetSelectedTextAttrib);
}

static int cocoaTouchTextSetSelectionAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetSelectionAttrib);
}

static int cocoaTouchTextSetSelectionPosAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetSelectionPosAttrib);
}

static int cocoaTouchTextSetCaretAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetCaretAttrib);
}

static int cocoaTouchTextSetCaretPosAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetCaretPosAttrib);
}

static int cocoaTouchTextSetInsertAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetInsertAttrib);
}

static int cocoaTouchTextSetAppendAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetAppendAttrib);
}

static int cocoaTouchTextSetScrollToAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetScrollToAttrib);
}

static int cocoaTouchTextSetScrollToPosAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetScrollToPosAttrib);
}

static int cocoaTouchTextSetClipboardAttribSilent(Ihandle* ih, const char* value)
{
	return cocoaTouchTextSetSilent(ih, value, cocoaTouchTextSetClipboardAttrib);
}

IUP_SDK_API void iupdrvTextInitClass(Iclass* ic)
{
	ic->Map = cocoaTouchTextMapMethod;
	ic->UnMap = iupdrvBaseUnMapMethod;

	iupClassRegisterAttribute(ic, "VALUE", cocoaTouchTextGetValueAttrib, cocoaTouchTextSetValueAttribSilent, NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "BGCOLOR", NULL, cocoaTouchTextSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_DEFAULT);
	iupClassRegisterAttribute(ic, "FGCOLOR", NULL, cocoaTouchTextSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);
	iupClassRegisterAttribute(ic, "READONLY", cocoaTouchTextGetReadOnlyAttrib, cocoaTouchTextSetReadOnlyAttrib, NULL, NULL, IUPAF_DEFAULT);
	iupClassRegisterAttribute(ic, "CUEBANNER", NULL, cocoaTouchTextSetCueBannerAttrib, NULL, NULL, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "PASSWORD", NULL, cocoaTouchTextSetPasswordAttrib, NULL, NULL, IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "AUTOCORRECT", NULL, cocoaTouchTextSetAutoCorrectAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "ALIGNMENT", NULL, cocoaTouchTextSetAlignmentAttrib, IUPAF_SAMEASSYSTEM, "ALEFT", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "BORDER", NULL, cocoaTouchTextSetBorderAttrib, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "PADDING", iupTextGetPaddingAttrib, cocoaTouchTextSetPaddingAttrib, IUPAF_SAMEASSYSTEM, "0x0", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "TABSIZE", NULL, cocoaTouchTextSetTabSizeAttrib, IUPAF_SAMEASSYSTEM, "8", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "NC", iupTextGetNCAttrib, cocoaTouchTextSetNCAttrib, NULL, NULL, IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "FILTER", NULL, cocoaTouchTextSetFilterAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

	iupClassRegisterAttribute(ic, "COUNT", cocoaTouchTextGetCountAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "LINECOUNT", cocoaTouchTextGetLineCountAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SCROLLVISIBLE", cocoaTouchTextGetScrollVisibleAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "LINEVALUE", cocoaTouchTextGetLineValueAttrib, NULL, NULL, NULL, IUPAF_READONLY|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);

	iupClassRegisterAttribute(ic, "SELECTEDTEXT",cocoaTouchTextGetSelectedTextAttrib, cocoaTouchTextSetSelectedTextAttribSilent, NULL, NULL, IUPAF_NO_SAVE|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SELECTION", cocoaTouchTextGetSelectionAttrib, cocoaTouchTextSetSelectionAttribSilent, NULL, NULL, IUPAF_NO_SAVE|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SELECTIONPOS",cocoaTouchTextGetSelectionPosAttrib, cocoaTouchTextSetSelectionPosAttribSilent, NULL, NULL, IUPAF_NO_SAVE|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "CARET", cocoaTouchTextGetCaretAttrib, cocoaTouchTextSetCaretAttribSilent, NULL, NULL, IUPAF_NO_SAVE|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "CARETPOS", cocoaTouchTextGetCaretPosAttrib, cocoaTouchTextSetCaretPosAttribSilent, NULL, NULL, IUPAF_NO_SAVE|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);

	iupClassRegisterAttribute(ic, "INSERT", NULL, cocoaTouchTextSetInsertAttribSilent, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "APPEND", NULL, cocoaTouchTextSetAppendAttribSilent, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SCROLLTO", NULL, cocoaTouchTextSetScrollToAttribSilent, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SCROLLTOPOS", NULL, cocoaTouchTextSetScrollToPosAttribSilent, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "CLIPBOARD", NULL, cocoaTouchTextSetClipboardAttribSilent, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

	iupClassRegisterAttribute(ic, "SPINVALUE", cocoaTouchTextGetSpinValueAttrib, cocoaTouchTextSetSpinValueAttrib, NULL, NULL, IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SPINMIN", NULL, cocoaTouchTextSetSpinMinAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SPINMAX", NULL, cocoaTouchTextSetSpinMaxAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SPININC", NULL, cocoaTouchTextSetSpinIncAttrib, IUPAF_SAMEASSYSTEM, "1", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SPINWRAP", NULL, cocoaTouchTextSetSpinWrapAttrib, NULL, NULL, IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SPINAUTO", NULL, NULL, IUPAF_SAMEASSYSTEM, "YES", IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "SPINALIGN", NULL, NULL, IUPAF_SAMEASSYSTEM, "RIGHT", IUPAF_NO_INHERIT);

	iupClassRegisterAttribute(ic, "FORMATTING", iupTextGetFormattingAttrib, iupTextSetFormattingAttrib, NULL, NULL, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "TABSARRAY", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "ADDFORMATTAG", NULL, iupTextSetAddFormatTagAttrib, NULL, NULL, IUPAF_IHANDLENAME|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "ADDFORMATTAG_HANDLE", NULL, iupTextSetAddFormatTagHandleAttrib, NULL, NULL, IUPAF_IHANDLE|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
	iupClassRegisterAttribute(ic, "REMOVEFORMATTING", NULL, cocoaTouchTextSetRemoveFormattingAttrib, NULL, NULL, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

	/* UITextField / UITextView have no overwrite mode. */
	iupClassRegisterAttribute(ic, "OVERWRITE", NULL, NULL, NULL, NULL, IUPAF_NO_INHERIT);
}
