def export(pose, write):
    write('ride', 2, [pose(i / 8, ride=True) for i in range(9)])
    write('throw', .42, [pose(i / 8, ride=True, push=True) for i in range(9)])
