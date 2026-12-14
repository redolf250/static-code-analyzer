export class Shape {
    area() { return this.size() * 2; }
    size() { return 1; }
    later = () => this.area();
}
