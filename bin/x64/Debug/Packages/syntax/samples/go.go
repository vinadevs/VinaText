package main

import "fmt"

// Greeter greets.
type Greeter struct{ Name string }

func (g Greeter) Greet() string { return fmt.Sprintf("Hello, %s", g.Name) }

func main() {
	for i := 0; i < 3; i++ {
		fmt.Println(Greeter{"Go"}.Greet(), i)
	}
}
