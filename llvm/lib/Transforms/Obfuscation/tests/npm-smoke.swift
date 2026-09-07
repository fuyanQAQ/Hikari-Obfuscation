enum TestError: Error { case negative }

@inline(never)
func checked(_ value: Int) throws -> Int {
    if value < 0 { throw TestError.negative }
    return value &* 3
}

@inline(never)
func identity<T>(_ value: T) -> T { value }

@main
struct SmokeTest {
    static func main() async {
        var result = 0
        for i in 0..<64 {
            result += (try? checked(identity(i))) ?? -1
        }
        do {
            _ = try checked(-1)
            print("missing error")
        } catch {
            print("caught")
        }
        print(result)
    }
}
