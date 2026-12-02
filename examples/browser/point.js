function run({ _initialize, point_field_size, point_length }) {
  _initialize();
  const size = point_field_size(0);
  const length = point_length(3, 4);
  return `point_field_size(0) = ${size}\npoint_length(3, 4) = ${length}`;
}
