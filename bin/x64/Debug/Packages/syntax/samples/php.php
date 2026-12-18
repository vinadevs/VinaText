<?php
// PHP sample
namespace App;
class User {
    public function __construct(private string $name = "World") {}
    public function greet(): string { return "Hello, {$this->name}"; }
}
echo (new User())->greet();
?>
