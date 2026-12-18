use std::collections::HashMap;

/// Documentation
#[derive(Debug, Clone)]
struct Point { x: f64, y: f64 }

fn main() {
    let mut map: HashMap<&str, i32> = HashMap::new();
    map.insert("one", 1); // comment
    let p = Point { x: 1.0, y: 2.5 };
    println!("{:?} {}", p, r#"raw"#);
}
