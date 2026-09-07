target triple = "arm64-apple-macosx26.0.0"

declare i32 @ordinary(i32)
declare swiftcc i32 @swift_target(i32)
declare i32 @objc_test(i32)
declare i32 @aggregate(ptr byval(i32))

define i32 @eligible(ptr %p, i32 %x) {
  store volatile i32 %x, ptr %p
  %r = call i32 @ordinary(i32 %x)
  ret i32 %r
}

define i32 @keep_tail(i32 %x) {
  %r = tail call i32 @ordinary(i32 %x)
  ret i32 %r
}

define i32 @keep_swift(i32 %x) {
  %r = call swiftcc i32 @swift_target(i32 %x)
  ret i32 %r
}

define i32 @keep_objc(i32 %x) {
  %r = call i32 @objc_test(i32 %x)
  ret i32 %r
}

define i32 @keep_bundle(i32 %x) {
  %r = call i32 @ordinary(i32 %x) [ "deopt"(i32 %x) ]
  ret i32 %r
}

define i32 @keep_byval(ptr %p) {
  %r = call i32 @aggregate(ptr byval(i32) %p)
  ret i32 %r
}
