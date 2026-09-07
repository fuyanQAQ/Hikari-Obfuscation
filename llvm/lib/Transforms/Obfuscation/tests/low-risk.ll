target triple = "arm64-apple-macosx13.0.0"

@escaped = internal global i32 42
@volatile_state = internal global i32 43
@atomic_state = internal global i32 44
@partial_state = internal global i32 45
declare void @escape(ptr)

define i32 @global_accesses() {
entry:
  call void @escape(ptr @escaped)
  %a = load i32, ptr @escaped
  %b = load volatile i32, ptr @volatile_state
  store atomic i32 1, ptr @atomic_state release, align 4
  %c = load i32, ptr @atomic_state
  %d = load i8, ptr @partial_state
  %e = load i32, ptr @partial_state
  %r = add i32 %a, %b
  %s = add i32 %r, %c
  %t = add i32 %s, %e
  ret i32 %t
}

define i32 @arithmetic(i32 %x, i32 %y) {
entry:
  %first = alloca i32, align 4
  %a = add i32 %x, %y
  %second = alloca i32, align 4
  store volatile i32 %a, ptr %second
  %b = mul i32 %a, 3
  %c = xor i32 %b, %y
  ret i32 %c
}

define <2 x i32> @vector_math(<2 x i32> %x, <2 x i32> %y) {
entry:
  %a = add <2 x i32> %x, %y
  ret <2 x i32> %a
}
