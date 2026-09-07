target triple = "arm64-apple-macosx13.0.0"

declare signext i8 @ordinary(i8 signext)
declare swiftcc i32 @swift_target(i32)
declare ptr @objc_retain(ptr)
declare void @byval_target(ptr byval(i32))
declare void @variadic(i32, ...)

define signext i8 @wrap_allowed(i8 signext %x) {
entry:
  %v = call signext i8 @ordinary(i8 signext %x)
  ret i8 %v
}

define i32 @keep_swift(i32 %x) {
entry:
  %v = call swiftcc i32 @swift_target(i32 %x)
  ret i32 %v
}

define ptr @keep_arc(ptr %x) {
entry:
  %v = call ptr @objc_retain(ptr %x)
  ret ptr %v
}

define void @keep_special(ptr %x) {
entry:
  call void @byval_target(ptr byval(i32) %x)
  call void (i32, ...) @variadic(i32 1, i32 2)
  ret void
}
