using System;

namespace Demo
{
    /// <summary>Greeter</summary>
    public class Greeter
    {
        private readonly string name = "World";
        public string Greet() => $"Hello, {name}!";
        public static void Main() { Console.WriteLine(new Greeter().Greet()); }
    }
}
