# Ruby sample
class Greeter
  attr_reader :name
  def initialize(name = "World")
    @name = name
  end
  def greet = "Hello, #{@name}!"
end
puts Greeter.new.greet if __FILE__ == $0
