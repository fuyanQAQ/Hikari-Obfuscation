target triple = "arm64-apple-macosx26.0.0"

@name = private constant [6 x i8] c"value\00", section "__TEXT,__objc_methname,cstring_literals"
@badname = private constant [3 x i8] c"bad"
@OBJC_SELECTOR_REFERENCES_shared = private global ptr @name, section "__DATA,__objc_selrefs,literal_pointers,no_dead_strip"
@OBJC_SELECTOR_REFERENCES_bad = private global ptr @badname, section "__DATA,__objc_selrefs,literal_pointers,no_dead_strip"
@OBJC_SELECTOR_REFERENCES_null = private global ptr null, section "__DATA,__objc_selrefs,literal_pointers,no_dead_strip"
@OBJC_SELECTOR_REFERENCES_escape = private global ptr @name, section "__DATA,__objc_selrefs,literal_pointers,no_dead_strip"
@OBJC_SELECTOR_REFERENCES_volatile = private global ptr @name, section "__DATA,__objc_selrefs,literal_pointers,no_dead_strip"
@OBJC_SELECTOR_REFERENCES_atomic = private global ptr @name, section "__DATA,__objc_selrefs,literal_pointers,no_dead_strip"
@OBJC_SELECTOR_REFERENCES_offset = private global ptr getelementptr (i8, ptr @name, i64 1), section "__DATA,__objc_selrefs,literal_pointers,no_dead_strip"
@OBJC_CLASS_$_Test = external global ptr
@OBJC_CLASSLIST_REFERENCES_test = private global ptr @OBJC_CLASS_$_Test, section "__DATA,__objc_classrefs,regular,no_dead_strip"
@llvm.compiler.used = appending global [3 x ptr] [ptr @OBJC_SELECTOR_REFERENCES_shared, ptr @name, ptr @OBJC_CLASSLIST_REFERENCES_test], section "llvm.metadata"
@llvm.used = appending global [1 x ptr] [ptr @OBJC_SELECTOR_REFERENCES_shared], section "llvm.metadata"

declare void @consume(ptr)

define ptr @selected() {
  %sel = load ptr, ptr @OBJC_SELECTOR_REFERENCES_shared
  ret ptr %sel
}

define ptr @excluded() !MD_obf !0 {
  %sel = load ptr, ptr @OBJC_SELECTOR_REFERENCES_shared
  ret ptr %sel
}

define ptr @keep_class() {
  %cls = load ptr, ptr @OBJC_CLASSLIST_REFERENCES_test
  ret ptr %cls
}

define ptr @keep_bad() {
  %sel = load ptr, ptr @OBJC_SELECTOR_REFERENCES_bad
  ret ptr %sel
}

define ptr @keep_null() {
  %sel = load ptr, ptr @OBJC_SELECTOR_REFERENCES_null
  ret ptr %sel
}

define ptr @keep_escape() {
  call void @consume(ptr @OBJC_SELECTOR_REFERENCES_escape)
  %sel = load ptr, ptr @OBJC_SELECTOR_REFERENCES_escape
  ret ptr %sel
}

define ptr @keep_volatile() {
  %sel = load volatile ptr, ptr @OBJC_SELECTOR_REFERENCES_volatile
  ret ptr %sel
}

define ptr @keep_atomic() {
  %sel = load atomic ptr, ptr @OBJC_SELECTOR_REFERENCES_atomic acquire, align 8
  ret ptr %sel
}

define ptr @keep_offset() {
  %sel = load ptr, ptr @OBJC_SELECTOR_REFERENCES_offset
  ret ptr %sel
}

define ptr @keep_readonly() memory(read) {
  %sel = load ptr, ptr @OBJC_SELECTOR_REFERENCES_shared
  ret ptr %sel
}

!0 = !{!"nofco"}
