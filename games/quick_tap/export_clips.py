def export(pose, write):
    write('button_press', .23, [pose(i / 8, push=True) for i in range(9)])
