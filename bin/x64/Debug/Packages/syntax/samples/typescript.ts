interface User {
  id: number;
  name?: string;
}

export function greet<T extends User>(user: T): string {
  return `Hello, ${user.name ?? "anonymous"}`; // comment
}
