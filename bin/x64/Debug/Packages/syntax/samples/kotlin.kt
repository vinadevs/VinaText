// Kotlin sample
data class User(val id: Int, val name: String?)

fun main() {
    val users = listOf(User(1, "Ann"), User(2, null))
    for (u in users) println(u.name ?: "unknown")
}
