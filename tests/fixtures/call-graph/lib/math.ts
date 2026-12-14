export const square = (x: number) => x * x;
export function helper() {
    return factorial(3);
}
function factorial(n: number): number {
    return n <= 1 ? 1 : n * factorial(n - 1);
}
