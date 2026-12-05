"""Bounded observation recipes. EU-specific navigation and quest departure are disabled."""
RECIPES={
 'hall-entry-presence':{'targets':['B'],'trace':[], 'packet_ids':['0x6201','0x6101'],
   'prepare':'Use a dedicated US lane, saved hunter and configured hall; keep the peer in that hall.',
   'steps':['Enter the gathering hall using normal controls.','Remain stationary for presence updates.'],
   'questions':['B length values and minidata source/output correspondence','identity/roster transitions at hall entry']},
 'hunter-state':{'targets':['B','X'],'trace':[], 'packet_ids':['0x6101','0x6402','0x6404'],
   'prepare':'Both hunters visible in an ordinary hall; no quest departure.',
   'steps':['Change one hunter state through ordinary hall controls.','Return to the starting state.'],
   'questions':['state-dependent B bytes','X10/15 written ranges and actual transmitted residue']},
 'quest-advertisement':{'targets':['room','I','B'],'trace':[0x0889ca88], 'packet_ids':['0x6606'],
   'prepare':'PSP hunter at the quest counter, peer waiting in the hall.',
   'steps':['Post one quest.','Wait for board advertisement.','Cancel the posting.'],
   'questions':['room input and nested I output','length/conditional operations in mapped room writers']},
 'quest-details':{'targets':['I','D','B'],'trace':[0x0889ca88], 'packet_ids':['0x6601','0x6602','0x6605'],
   'prepare':'Peer has posted a known quest; PSP at the board.',
   'steps':['Open the posted quest.','Confirm details.','Close details without departing.'],
   'questions':['variable roster count and nested I/D/B calls','details request/response context']},
 'quest-membership-cancellation':{'targets':['I','D','B'],'trace':[0x0889ca88], 'packet_ids':['0x6603','0x6604','0x6605','0x6608','0x6101'],
   'prepare':'Peer has posted a known quest; PSP at its details screen.',
   'steps':['Accept membership.','Cancel PSP membership.','Rejoin.','Cancel posting on the peer and wait for ordinary hall state.'],
   'questions':['join/leave nested fields and state-dependent minidata','membership settlement and cancellation']}}

TARGETS={
 'I':{'address':0x088b0240,'kind':'append','source_reg':'a1','input_bytes':8},
 'D':{'address':0x088b0284,'kind':'append','source_reg':'a1','input_bytes':20},
 'B':{'address':0x088b02c8,'kind':'append','source_reg':'a1','input_bytes':164},
 'room':{'address':0x088b63a4,'kind':'object','source_reg':'a0','input_bytes':100},
 'X':{'address':0x0889d8a8,'kind':'x_input','source_reg':'a3','input_bytes':16,'subtypes':[10,14,15]}}

# Reuse the membership recipe; observe candidate state/result boundaries, not a claimed UI trigger.
RECIPES['quest-dissolution']={**RECIPES['quest-membership-cancellation'],
 'targets':['I','D','B','room_result','room_error_branch','room_event15','room_event16','room_event17'],
 'steps':['Join the iPad quest manually.','Wait for spontaneous dissolution; do not cancel or depart.'],
 'questions':['which room result/branch or registered callback precedes membership loss','exact notification caller remains unresolved']}
for name,address in [('room_result',0x0889a88c),('room_error_branch',0x0889a8f8),('room_event15',0x0889c144),('room_event16',0x0889c1ac),('room_event17',0x0889c214)]:
 TARGETS[name]={'address':address,'kind':'event','input_bytes':0,'evidence_note':'cached callback registration/continuation; not a proven dissolution notification'}
