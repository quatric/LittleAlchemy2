// Prints the on-screen window ids (and titles) of a process: osascript -l JavaScript winids.js <pid>
ObjC.import('CoreGraphics');
function run(argv) {
	var pid = parseInt(argv[0]), out = [];
	var l = ObjC.deepUnwrap(ObjC.castRefToObject($.CGWindowListCopyWindowInfo($.kCGWindowListOptionOnScreenOnly, 0)));
	for (var w of l) if (w.kCGWindowOwnerPID === pid && w.kCGWindowBounds.Height > 50) out.push(w.kCGWindowNumber + ' ' + (w.kCGWindowName || ''));
	return out.join('\n');
}
