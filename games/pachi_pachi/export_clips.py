"""Fixed seated gestures. Both hands travel together across the body."""
from motion import rotation, SIDES

def export(motion, write):
    for name,direction in [('seated',0),('point_left',1),('point_right',-1),('fall_seated',None)]:
        p = motion.idle(0)
        motion.hips(p,y=.54-motion.rest['Hips'][1])
        for side,sign in SIDES:
            p[side+'UpperLeg'] = rotation(-87)
            p[side+'LowerLeg'] = rotation(91)
            p[side+'Foot'] = rotation(-4)
            target = ((sign*.21+direction*.35,1.00,.50-abs(direction)*.125)
                      if direction is not None else (sign*.43,1.57,.16))
            motion.reach(p,side+'Hand',target,(sign*.58,.77,.05),rotation(0,-sign*90))
            motion.fingers(p,'open',.55,side)
        write(name,1,[p,p])
